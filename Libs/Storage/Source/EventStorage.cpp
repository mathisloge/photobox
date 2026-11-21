// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Storage/EventStorage.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <format>
#include <set>
#include <Pbox/Core/Describe.hpp>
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

// Never overwrite a photo. A second photo with the same stem gets "_2" and so on. The stem is free only when no file
// with any of the extensions exists, so a JPEG and its RAW always move together.
std::string freeStem(const std::filesystem::path &folder,
                     const std::string &stem,
                     const std::vector<std::string> &extensions)
{
    const auto taken = [&](const std::string &candidate) {
        return std::ranges::any_of(extensions, [&](const std::string &extension) {
            return std::filesystem::exists(folder / (candidate + extension));
        });
    };
    auto candidate = stem;
    for (int n = 2; taken(candidate); ++n)
    {
        candidate = std::format("{}_{}", stem, n);
    }
    return candidate;
}

// Where the upload queue finds a photo, relative to the event folder.
std::string queuedName(const std::filesystem::path &file)
{
    return std::format("{}/{}", kPhotoFolder, file.filename().string());
}
} // namespace

std::optional<std::uint64_t> measureFreeSpace(const std::filesystem::path &folder)
{
    std::error_code error;
    const auto space = std::filesystem::space(folder, error);
    if (error)
    {
        LOG_TRACE_L1(logger_storage(), "The free space of {} is not known: {}", folder.string(), error.message());
        return std::nullopt;
    }
    return space.available;
}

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
        auto written = storage.writeJpeg(image, raw, name);
        file = std::move(written.jpeg);
        if (file.has_value())
        {
            storage.queue(*file);
        }
        // Measured before the keep completes, so a check right after it sees what the write left.
        storage.measureSpace();
        // The guest's photo does not wait for the RAW. It is moved out first, because the receiver may destroy this.
        if (written.raw_file.has_value())
        {
            storage.spawnRawWrite(std::move(*raw), std::move(*written.raw_file));
        }
        finish();
    }

    virtual void finish() noexcept = 0;

    EncodedImage image;
    std::optional<RawPhoto> raw;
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

    KeepOperation(EventStorage &storage,
                  EncodedImage photo,
                  std::optional<RawPhoto> raw_photo,
                  PhotoName photo_name,
                  Receiver receiver)
        : storage{&storage}
        , receiver{std::move(receiver)}
    {
        image = std::move(photo);
        raw = std::move(raw_photo);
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
    std::optional<RawPhoto> raw;
    PhotoName name;

    template <stdexec::receiver Receiver>
    KeepOperation<Receiver> connect(Receiver receiver) &&
    {
        return KeepOperation<Receiver>{
            *storage, std::move(image), std::move(raw), std::move(name), std::move(receiver)};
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
    scope_.spawn(stdexec::starts_on(storage_thread_, watchSpace()) |
                 stdexec::upon_error([](std::exception_ptr error) noexcept {
                     LOG_ERROR(logger_storage(), "The free space is no longer measured: {}", describe(error));
                 }));
}

EventStorage::~EventStorage()
{
    if (not shut_down_)
    {
        std::fputs("EventStorage destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

KeepSender EventStorage::keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name)
{
    return KeepSenderImpl{this, std::move(image), std::move(raw), std::move(name)};
}

template <class Receiver>
void KeepOperation<Receiver>::start() & noexcept
{
    submit(*storage);
}

void EventStorage::spawnKeep(Detail::PendingKeep &keep)
{
    // Keeping a photo must never be cut short.
    scope_.spawn(stdexec::unstoppable(stdexec::schedule(storage_thread_) |
                                      stdexec::then([this, &keep]() noexcept { keep.run(*this); })));
}

void EventStorage::spawnRawWrite(RawPhoto raw, std::filesystem::path file)
{
    // A RAW must never be lost either, so its write is not cut short and shutdown waits for it.
    scope_.spawn(stdexec::unstoppable(
        stdexec::schedule(storage_thread_) |
        stdexec::then([this, raw = std::move(raw), file = std::move(file)]() noexcept { writeRaw(raw, file); })));
}

ShutdownSender EventStorage::shutdown()
{
    scope_.request_stop();
    // A shutdown must always finish, so it ignores the caller's stop.
    return stdexec::unstoppable(stdexec::starts_on(storage_thread_, shutDownTargets()) |
                                stdexec::upon_error([this](std::exception_ptr) noexcept { shut_down_ = true; }) |
                                stdexec::upon_stopped([this]() noexcept { shut_down_ = true; }));
}

bool EventStorage::savesFailing() const
{
    return saves_failing_;
}

std::optional<std::uint64_t> EventStorage::freeBytes() const
{
    const std::scoped_lock lock{free_bytes_mutex_};
    return free_bytes_;
}

void EventStorage::setSpaceObserver(SpaceObserver observer)
{
    const std::scoped_lock lock{space_observer_mutex_};
    space_observer_ = std::move(observer);
    if (space_observer_)
    {
        space_observer_();
    }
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
    measureSpace();
}

EventStorage::Written EventStorage::writeJpeg(const EncodedImage &image,
                                              const std::optional<RawPhoto> &raw,
                                              const PhotoName &name)
{
    Written written;
    try
    {
        const auto folder = options_.event_folder / kPhotoFolder;
        if (std::filesystem::create_directories(folder))
        {
            // New folders only survive a power cut once their parents are flushed too.
            syncFolder(options_.event_folder);
            syncFolder(options_.event_folder.parent_path());
        }
        std::vector<std::string> extensions{".jpg"};
        if (raw.has_value())
        {
            extensions.push_back("." + raw->extension);
        }
        // The stem is free for both names. Once the JPEG exists, no later keep can take the RAW's name either.
        const auto stem =
            folder / freeStem(folder, std::filesystem::path{photoFileName(name)}.stem().string(), extensions);
        auto file = stem;
        file += ".jpg";
        auto raw_file = raw.transform([&](const RawPhoto &photo) {
            auto named = stem;
            named += "." + photo.extension;
            return named;
        });
        LOG_TRACE_L1(logger_storage(), "Writing the JPEG {}", file.string());
        writeFileAtomically(file, image.bytes());
        saves_failing_ = false;
        written = {.jpeg = queuedName(file), .raw_file = std::move(raw_file)};
    }
    catch (const std::exception &error)
    {
        // The photo still goes back to the session, so it can be shown and printed.
        LOG_ERROR(logger_storage(), "A photo could not be saved: {}", error.what());
        saves_failing_ = true;
    }
    return written;
}

void EventStorage::writeRaw(const RawPhoto &raw, const std::filesystem::path &file)
{
    // A RAW that fails must not fail the shot, so saves_failing_ stays as the JPEG left it.
    bool saved{false};
    try
    {
        LOG_TRACE_L1(logger_storage(), "Writing the RAW {}", file.string());
        writeFileAtomically(file, raw.bytes.bytes());
        saved = true;
    }
    catch (const std::exception &error)
    {
        LOG_ERROR(logger_storage(), "A RAW could not be saved: {}", error.what());
    }
    if (saved)
    {
        // Its JPEG was queued when the keep completed, so a target never holds a RAW without its JPEG.
        queue(queuedName(file));
    }
    measureSpace();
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
    // Their names start with the time they were taken, so this is the order they were kept in. A RAW sorts before its
    // JPEG here, which is accepted because both are sent.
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

stdexec::task<void> EventStorage::runTarget(Target &target)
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

stdexec::task<void> EventStorage::shutDownTargets()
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

WarningChannel EventStorage::useWarningChannel(WarningChannel channel)
{
    const std::scoped_lock lock{warning_mutex_};
    // Without a measurement the storage knows nothing, so what the channel shows stays.
    if (warnings_.has_value())
    {
        channel.publish(*warnings_);
    }
    return std::exchange(warning_channel_, std::move(channel));
}

void EventStorage::updateWarnings(std::optional<std::uint64_t> measured)
{
    std::vector<GuestWarning> warnings;
    if (saves_failing_)
    {
        warnings.push_back(
            {.id = "storage.saves-failing",
             .importance = WarningImportance::Critical,
             .text = PBOX_WARNING_TEXT("EventStorage",
                                       "Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid.")});
    }
    else if (measured.has_value() and *measured < kLowSpaceBytes)
    {
        const auto steps = *measured / kFreeSpaceStep;
        auto text =
            PBOX_WARNING_TEXT("EventStorage", "Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid.");
        text.values.emplace_back(static_cast<double>(steps * kFreeSpaceStep) / 1e9);
        warnings.push_back(
            {.id = "storage.low-space", .importance = WarningImportance::Notice, .text = std::move(text)});
    }
    const std::scoped_lock lock{warning_mutex_};
    if (warnings_ == warnings)
    {
        return;
    }
    warnings_ = std::move(warnings);
    LOG_TRACE_L1(logger_storage(), "The storage raises {} warnings", warnings_->size());
    // A keep must still complete, so a delivery that throws only costs the news.
    try
    {
        warning_channel_.publish(*warnings_);
    }
    catch (...)
    {
        LOG_ERROR(logger_storage(), "The warnings could not be told: {}", describe(std::current_exception()));
    }
}

void EventStorage::measureSpace()
{
    std::optional<std::uint64_t> measured;
    try
    {
        measured = options_.measure_space(options_.event_folder);
    }
    catch (...)
    {
        LOG_WARNING(logger_storage(), "The free space could not be measured: {}", describe(std::current_exception()));
    }
    LOG_TRACE_L1(logger_storage(),
                 "{} bytes are free in {}",
                 measured.has_value() ? std::to_string(*measured) : std::string{"Unknown"},
                 options_.event_folder.string());
    std::optional<std::uint64_t> previous;
    {
        const std::scoped_lock lock{free_bytes_mutex_};
        previous = std::exchange(free_bytes_, measured);
    }
    // Logged only when the limit is crossed, because the space is measured every few seconds.
    const auto low = [](const std::optional<std::uint64_t> &bytes) {
        return bytes.has_value() and *bytes < kLowSpaceBytes;
    };
    if (low(measured) and not low(previous))
    {
        LOG_WARNING(logger_storage(), "Only {} bytes are free for the event's photos", *measured);
    }
    else if (low(previous) and not low(measured))
    {
        LOG_INFO(logger_storage(), "The event's photos have enough space again");
    }
    updateWarnings(measured);
    const SpaceReport report{.free_steps =
                                 measured.transform([](std::uint64_t bytes) { return bytes / kFreeSpaceStep; }),
                             .saves_failing = saves_failing_};
    if (std::exchange(reported_, report) == report)
    {
        return;
    }
    const std::scoped_lock lock{space_observer_mutex_};
    if (not space_observer_)
    {
        return;
    }
    // A keep must still complete, so an observer that throws only costs the news.
    try
    {
        space_observer_();
    }
    catch (...)
    {
        LOG_ERROR(logger_storage(), "The free space could not be told: {}", describe(std::current_exception()));
    }
}

stdexec::task<void> EventStorage::watchSpace()
{
    // A disk may fill from elsewhere, so the space is measured now and then and not only after a write.
    while (true)
    {
        co_await storage_thread_.schedule_after(options_.space_check);
        // A stdexec::task does not skip the next step after a stop, so the loop ends here, or a shutdown never
        // sees the scope empty.
        if ((co_await stdexec::read_env(stdexec::get_stop_token)).stop_requested())
        {
            co_return;
        }
        measureSpace();
    }
}
} // namespace Pbox
