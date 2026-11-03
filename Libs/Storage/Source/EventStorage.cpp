// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Storage/EventStorage.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <format>
#include <set>
#include <Pbox/Files/AtomicFile.hpp>
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Storage/PhotoFileName.hpp"
#include "UploadQueue.hpp"

DEFINE_LOGGER(storage);

namespace Pbox
{
namespace
{
constexpr std::string_view kQueueFile = "uploads.txt";
constexpr std::string_view kPhotoFolder = "photos";

std::string describe(const std::exception_ptr &error)
{
    try
    {
        std::rethrow_exception(error);
    }
    catch (const std::exception &exception)
    {
        return exception.what();
    }
    catch (...)
    {
        return "unknown error";
    }
}

// Never overwrite a photo. A second photo with the same name gets "_2" and so on.
std::filesystem::path freeName(const std::filesystem::path &folder, const std::string &name)
{
    const std::filesystem::path base{name};
    auto candidate = folder / base;
    for (int n = 2; std::filesystem::exists(candidate); ++n)
    {
        candidate = folder / std::format("{}_{}{}", base.stem().string(), n, base.extension().string());
    }
    return candidate;
}
} // namespace

void forgetUploads(const std::filesystem::path &event_folder, const std::vector<std::string> &targets)
{
    const auto file = event_folder / kQueueFile;
    std::error_code error;
    if (not std::filesystem::exists(file, error))
    {
        return;
    }
    auto loaded = loadUploadQueue(file, event_folder, {}, {targets.begin(), targets.end()});
    if (not loaded.readable)
    {
        LOG_WARNING(logger_storage(), "The upload queue {} could not be read, so it is left as it is", file.string());
        return;
    }
    // Nothing to drop means nothing to risk, so the file stays as it is.
    if (loaded.forgotten == 0)
    {
        return;
    }
    try
    {
        saveUploadQueue(file, loaded.uploads);
        LOG_INFO(logger_storage(), "{} waiting uploads were dropped from {}", loaded.forgotten, file.string());
    }
    catch (const std::exception &failure)
    {
        LOG_ERROR(logger_storage(), "The upload queue {} could not be saved: {}", file.string(), failure.what());
    }
}

namespace Detail
{
/// The part of a keep the storage needs to finish it.
struct PendingKeep
{
    PendingKeep() = default;
    PendingKeep(const PendingKeep &) = delete;
    PendingKeep &operator=(const PendingKeep &) = delete;
    PendingKeep(PendingKeep &&) = delete;
    PendingKeep &operator=(PendingKeep &&) = delete;

    /// Friendship is not inherited, so the operations reach the storage through here.
    void submit(EventStorage &storage) noexcept
    {
        storage.spawnKeep(*this);
    }

    void run(EventStorage &storage) noexcept
    {
        file = storage.write(image, name);
        if (file.has_value())
        {
            storage.queue(*file);
        }
        finish();
    }

    virtual void finish() noexcept = 0;

    EncodedImage image;
    PhotoName name;
    std::optional<std::string> file;

  protected:
    ~PendingKeep() = default;
};
} // namespace Detail

namespace
{
template <class Receiver>
struct KeepOperation final : Detail::PendingKeep
{
    using operation_state_concept = stdexec::operation_state_t;

    KeepOperation(EventStorage &storage, EncodedImage photo, PhotoName photo_name, Receiver receiver)
        : storage{&storage}
        , receiver{std::move(receiver)}
    {
        image = std::move(photo);
        name = std::move(photo_name);
    }

    void start() & noexcept;

    void finish() noexcept override
    {
        stdexec::set_value(std::move(receiver), KeptPhoto{.image = std::move(image), .file = std::move(file)});
    }

    EventStorage *storage;
    Receiver receiver;
};

struct KeepSenderImpl
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(KeptPhoto)>;

    EventStorage *storage;
    EncodedImage image;
    PhotoName name;

    template <stdexec::receiver Receiver>
    KeepOperation<Receiver> connect(Receiver receiver) &&
    {
        return KeepOperation<Receiver>{*storage, std::move(image), std::move(name), std::move(receiver)};
    }
};
} // namespace

EventStorage::EventStorage(ExecutorScheduler storage_thread,
                           EventStorageOptions options,
                           std::vector<NamedTarget> targets)
    : storage_thread_{storage_thread}
    , options_{std::move(options)}
{
    for (auto &[id, target] : targets)
    {
        targets_.push_back({.id = std::move(id), .target = std::move(target)});
    }
    scope_.spawn(stdexec::schedule(storage_thread_) | stdexec::then([this]() noexcept { open(); }));
}

EventStorage::~EventStorage()
{
    if (not shut_down_)
    {
        std::fputs("EventStorage destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

KeepSender EventStorage::keep(EncodedImage image, PhotoName name)
{
    return KeepSenderImpl{this, std::move(image), std::move(name)};
}

template <class Receiver>
void KeepOperation<Receiver>::start() & noexcept
{
    submit(*storage);
}

void EventStorage::spawnKeep(Detail::PendingKeep &keep)
{
    scope_.spawn(stdexec::write_env(stdexec::schedule(storage_thread_) |
                                        stdexec::then([this, &keep]() noexcept { keep.run(*this); }),
                                    stdexec::prop{stdexec::get_stop_token, never_stopped_.get_token()}));
}

ShutdownSender EventStorage::shutdown()
{
    scope_.request_stop();
    // A shutdown must always finish, so it ignores the caller's stop.
    return stdexec::write_env(stdexec::starts_on(storage_thread_, shutDownTargets()) |
                                  stdexec::upon_error([this](std::exception_ptr) noexcept { shut_down_ = true; }) |
                                  stdexec::upon_stopped([this]() noexcept { shut_down_ = true; }),
                              stdexec::prop{stdexec::get_stop_token, never_stopped_.get_token()});
}

bool EventStorage::savesFailing() const
{
    return saves_failing_;
}

std::map<std::string, std::size_t> EventStorage::backlog() const
{
    const std::scoped_lock lock{backlog_mutex_};
    return backlog_;
}

void EventStorage::open()
{
    std::set<std::string> ids;
    for (const auto &target : targets_)
    {
        ids.insert(target.id);
    }
    auto loaded = loadUploadQueue(options_.event_folder / kQueueFile, options_.event_folder, ids);
    for (const auto &note : loaded.notes)
    {
        LOG_WARNING(logger_storage(), "{}", note);
    }
    for (auto &upload : loaded.uploads)
    {
        queue_.emplace_back(std::move(upload.target), std::move(upload.file));
    }
    queue_readable_ = loaded.readable;
    if (not loaded.notes.empty())
    {
        save();
    }
    updateBacklog();
    startIdleTargets();
}

std::optional<std::string> EventStorage::write(const EncodedImage &image, const PhotoName &name)
{
    try
    {
        const auto folder = options_.event_folder / kPhotoFolder;
        if (std::filesystem::create_directories(folder))
        {
            // New folders only survive a power cut once their parents are flushed too.
            syncFolder(options_.event_folder);
            syncFolder(options_.event_folder.parent_path());
        }
        const auto file = freeName(folder, photoFileName(name));
        writeFileAtomically(file, image.bytes());
        saves_failing_ = false;
        return std::format("{}/{}", kPhotoFolder, file.filename().string());
    }
    catch (const std::exception &error)
    {
        // The photo still goes back to the session, so it can be shown and printed.
        LOG_ERROR(logger_storage(), "A photo could not be saved: {}", error.what());
        saves_failing_ = true;
        return std::nullopt;
    }
}

void EventStorage::queue(const std::string &file)
{
    if (targets_.empty())
    {
        return;
    }
    for (const auto &target : targets_)
    {
        queue_.emplace_back(target.id, file);
    }
    save();
    updateBacklog();
    startIdleTargets();
}

void EventStorage::resend(std::string target_id)
{
    scope_.spawn(stdexec::schedule(storage_thread_) |
                 stdexec::then([this, target_id = std::move(target_id)]() noexcept { queueEverything(target_id); }));
}

void EventStorage::queueEverything(const std::string &target_id)
{
    if (std::ranges::none_of(targets_, [&](const Target &target) { return target.id == target_id; }))
    {
        LOG_WARNING(logger_storage(), "The photos cannot be sent again to '{}', which is not set up", target_id);
        return;
    }
    std::vector<std::string> files;
    try
    {
        // A folder that is not there yet just has no photos.
        const auto folder = options_.event_folder / kPhotoFolder;
        if (std::filesystem::exists(folder))
        {
            for (const auto &entry : std::filesystem::directory_iterator{folder})
            {
                // A file still being written has this ending until it is complete.
                if (entry.is_regular_file() and entry.path().extension() != ".tmp")
                {
                    files.push_back(std::format("{}/{}", kPhotoFolder, entry.path().filename().string()));
                }
            }
        }
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        // Half a list would send only some of the photos, and nobody would notice.
        LOG_ERROR(logger_storage(), "The photos could not be sent again: {}", error.what());
        return;
    }
    // Their names start with the time they were taken, so this is the order they were kept in.
    std::ranges::sort(files);
    for (auto &file : files)
    {
        if (not std::ranges::contains(queue_, std::pair{target_id, file}))
        {
            queue_.emplace_back(target_id, std::move(file));
        }
    }
    save();
    updateBacklog();
    startIdleTargets();
}

void EventStorage::save()
{
    // A queue that could not be read is kept as it is, so its copies are not lost.
    if (not queue_readable_)
    {
        LOG_WARNING(logger_storage(), "The upload queue was not saved, because it could not be read when it opened");
        return;
    }
    std::vector<QueuedUpload> uploads;
    for (const auto &[target, file] : queue_)
    {
        uploads.push_back({.target = target, .file = file});
    }
    try
    {
        saveUploadQueue(options_.event_folder / kQueueFile, uploads);
    }
    catch (const std::exception &error)
    {
        // The photos are in the event folder, so only the copies would be missed after a restart.
        LOG_ERROR(logger_storage(), "The upload queue could not be saved: {}", error.what());
    }
}

void EventStorage::startIdleTargets()
{
    if (scope_.get_stop_source().stop_requested())
    {
        return;
    }
    for (auto &target : targets_)
    {
        const bool waiting = std::ranges::any_of(queue_, [&](const auto &entry) { return entry.first == target.id; });
        if (waiting and not std::exchange(target.running, true))
        {
            // A loop that ends early may start again with the next photo.
            scope_.spawn(stdexec::starts_on(storage_thread_, runTarget(target)) |
                         stdexec::upon_error([&target](std::exception_ptr error) noexcept {
                             target.running = false;
                             LOG_ERROR(logger_storage(), "An upload loop stopped unexpectedly: {}", describe(error));
                         }) |
                         stdexec::upon_stopped([&target]() noexcept { target.running = false; }));
        }
    }
}

exec::task<void> EventStorage::runTarget(Target &target)
{
    auto wait = std::chrono::seconds::zero();
    while (true)
    {
        const auto next = std::ranges::find_if(queue_, [&](const auto &entry) { return entry.first == target.id; });
        if (next == queue_.end())
        {
            target.running = false;
            co_return;
        }
        const auto file = next->second;
        if (photoIsGone(options_.event_folder / file))
        {
            // A photo deleted by hand would otherwise hold up every photo behind it.
            LOG_WARNING(
                logger_storage(), "An upload of '{}' to '{}' was dropped, because the file is gone", file, target.id);
            queue_.erase(next);
            save();
            updateBacklog();
            continue;
        }
        const Upload upload{
            .file = options_.event_folder / file,
            .remote_path = std::format("{}/{}", options_.event_id, std::filesystem::path{file}.filename().string())};
        std::exception_ptr error;
        try
        {
            co_await target.target->upload(upload);
        }
        catch (...)
        {
            error = std::current_exception();
        }
        if (not error)
        {
            // The entry is looked up again, because new photos may have been queued meanwhile.
            const auto done = std::ranges::find_if(
                queue_, [&](const auto &entry) { return entry.first == target.id and entry.second == file; });
            if (done != queue_.end())
            {
                queue_.erase(done);
            }
            save();
            updateBacklog();
            wait = std::chrono::seconds::zero();
            continue;
        }
        if (wait == std::chrono::seconds::zero())
        {
            wait = options_.first_retry;
            LOG_WARNING(logger_storage(), "Uploading '{}' to '{}' failed: {}", file, target.id, describe(error));
        }
        else
        {
            wait = std::min(wait * 2, options_.max_retry);
            LOG_INFO(logger_storage(), "Uploading '{}' to '{}' failed again: {}", file, target.id, describe(error));
        }
        co_await storage_thread_.schedule_after(wait);
    }
}

exec::task<void> EventStorage::shutDownTargets()
{
    co_await scope_.on_empty();
    for (auto &target : targets_)
    {
        // Every target is shut down, even when one of them fails to.
        try
        {
            co_await target.target->shutdown();
        }
        catch (const std::exception &error)
        {
            LOG_ERROR(logger_storage(), "The target '{}' could not be shut down: {}", target.id, error.what());
        }
    }
    shut_down_ = true;
}

void EventStorage::updateBacklog()
{
    std::map<std::string, std::size_t> counts;
    for (const auto &target : targets_)
    {
        counts[target.id] = 0;
    }
    for (const auto &entry : queue_)
    {
        ++counts[entry.first];
    }
    const std::scoped_lock lock{backlog_mutex_};
    backlog_ = std::move(counts);
}
} // namespace Pbox
