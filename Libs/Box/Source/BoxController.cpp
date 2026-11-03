// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/BoxController.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <format>
#include <iterator>
#include <system_error>
#include <utility>
#include <Pbox/Collage/CollageFonts.hpp>
#include <Pbox/Collage/CollageTemplate.hpp>
#include <Pbox/Collage/Render.hpp>
#include <Pbox/Devices/Cups/Queues.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Storage/EventStorage.hpp>

DEFINE_LOGGER(box);

namespace Pbox
{
namespace
{
std::string describeError(const std::exception_ptr &error)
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

SettingsProblem busyProblem()
{
    return {.file = {},
            .line = std::nullopt,
            .field = {},
            .message = "another change is still being applied, try again once it is done"};
}

} // namespace

BoxController::BoxController(BoxControllerOptions options)
    : options_{std::move(options)}
    , store_{options_.data_folder}
{
    // Mistakes in the files never stop the box. The admin shows them, and the log keeps them.
    for (const auto &problem : store_.problems())
    {
        LOG_WARNING(logger_box(), "Settings: {}", describe(problem));
    }
    LOG_INFO(logger_box(), "Running the event '{}'", store_.currentEventId());
    loadEventFonts();
    devices_ = options_.build_devices(context());
    try
    {
        auto prepared = prepare(devices_);
        warnUnknownTriggers(prepared.config, devices_);
        giveCameraItsValues();
        buzzer_sessions_ = prepared.config.buzzers;
        rows_.push_back({.name = "camera", .kind = DeviceKind::Camera});
        followStatusOf(devices_);
        photobox_.emplace(options_.runtime,
                          PhotoboxDevices{.camera = options_.camera,
                                          .services = devices_.services(buzzer_sessions_),
                                          .wall_clock = options_.wall_clock},
                          std::move(prepared.config));
        // The camera's health is the box's to know, so its row follows the box.
        photobox_->addObserver([this](const GuestState &state) {
            bool changed{false};
            {
                const std::scoped_lock lock{status_mutex_};
                if (rows_.front().health != state.camera_health)
                {
                    rows_.front().health = state.camera_health;
                    changed = true;
                }
            }
            if (changed)
            {
                statusChanged();
            }
        });
        connectPresses(devices_);
        publishSnapshot(std::move(prepared.problems));
    }
    catch (...)
    {
        // The devices run already, and a device must never be dropped without its shutdown.
        stopping_ = true;
        cutPresses(devices_);
        if (photobox_.has_value())
        {
            stdexec::sync_wait(photobox_->shutdown());
        }
        stdexec::sync_wait(shutDownDevices(std::move(devices_)));
        throw;
    }
}

BoxController::~BoxController()
{
    if (not shut_down_)
    {
        std::fputs("BoxController destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

Photobox &BoxController::photobox()
{
    return *photobox_;
}

SettingsSnapshot BoxController::snapshot() const
{
    const std::scoped_lock lock{snapshot_mutex_};
    return snapshot_;
}

ApplySender BoxController::applyEvent(EventSettings event, BrokenFile broken)
{
    return scope_.nest(
        stdexec::starts_on(options_.settings_thread, exclusive(applyEventNow(std::move(event), broken))));
}

ApplySender BoxController::applyBox(BoxSettings box, BrokenFile broken)
{
    return scope_.nest(stdexec::starts_on(options_.settings_thread, exclusive(applyBoxNow(std::move(box), broken))));
}

ApplySender BoxController::switchEvent(std::string id, BrokenFile broken)
{
    return scope_.nest(stdexec::starts_on(options_.settings_thread, exclusive(switchEventNow(std::move(id), broken))));
}

ApplySender BoxController::createEvent(std::string name,
                                       std::optional<std::chrono::year_month_day> date,
                                       BrokenFile broken)
{
    return scope_.nest(
        stdexec::starts_on(options_.settings_thread, exclusive(createEventNow(std::move(name), date, broken))));
}

exec::task<std::vector<SettingsProblem>> BoxController::exclusive(exec::task<Outcome> change)
{
    // A change that arrives while the box shuts down would build devices nobody stops.
    if (stopping_)
    {
        co_await stdexec::just_stopped();
    }
    if (busy_)
    {
        co_return std::vector{busyProblem()};
    }
    // Set and cleared by hand, not by a guard: a stopped coroutine's frame may go away later on another thread.
    busy_ = true;
    Outcome outcome;
    try
    {
        outcome = co_await std::move(change);
    }
    catch (...)
    {
        busy_ = false;
        throw;
    }
    busy_ = false;
    if (not outcome.has_value())
    {
        co_await stdexec::just_stopped();
    }
    co_return std::move(*outcome);
}

exec::task<bool> BoxController::detach()
{
    co_return co_await (photobox_->detachDevices() | stdexec::then([](ServiceDevices) { return true; }) |
                        stdexec::upon_stopped([] { return false; }));
}

exec::task<BoxController::Outcome> BoxController::applyEventNow(EventSettings event, BrokenFile broken)
{
    if (auto saved = store_.saveEvent(std::move(event), broken); not saved)
    {
        co_return std::move(saved.error());
    }
    publishSnapshot({});
    auto prepared = prepare(devices_);
    warnUnknownTriggers(prepared.config, devices_);
    auto buzzers = prepared.config.buzzers;
    photobox_->configure(std::move(prepared.config));
    // The lights follow each buzzer's session, so new triggers hand the same devices back with new links.
    if (buzzers != buzzer_sessions_)
    {
        if (not co_await detach() or stopping_)
        {
            co_return std::nullopt;
        }
        photobox_->attachDevices(devices_.services(buzzers));
        buzzer_sessions_ = std::move(buzzers);
    }
    // A connected camera takes them at once, so a running session may get them part way through.
    giveCameraItsValues();
    publishSnapshot(prepared.problems);
    co_return std::move(prepared.problems);
}

namespace
{
// Only these settings name devices. The PIN and the current event do not.
BoxSettings devicesOf(BoxSettings box)
{
    box.admin_pin.clear();
    box.current_event.clear();
    return box;
}

std::vector<std::string> removedTargets(const BoxSettings &before, const BoxSettings &after)
{
    std::vector<std::string> removed;
    for (const auto &target : before.storage)
    {
        if (not std::ranges::contains(after.storage, target.id, &StorageTargetSettings::id))
        {
            removed.push_back(target.id);
        }
    }
    return removed;
}
} // namespace

exec::task<BoxController::Outcome> BoxController::applyBoxNow(BoxSettings box, BrokenFile broken)
{
    const bool devices_changed = devicesOf(box) != devicesOf(store_.box());
    auto removed = removedTargets(store_.box(), box);
    if (auto saved = store_.saveBox(std::move(box), broken); not saved)
    {
        co_return std::move(saved.error());
    }
    forgetInOtherEvents(removed);
    std::ranges::move(removed, std::back_inserter(forget_targets_));
    // Published at once, so a new PIN works even while the guests are still busy.
    publishSnapshot({});
    if (not devices_changed)
    {
        co_return std::vector<SettingsProblem>{};
    }
    co_return co_await replaceDevices();
}

void BoxController::forgetInOtherEvents(const std::vector<std::string> &removed)
{
    if (removed.empty())
    {
        return;
    }
    // A later target may get the same id, and it must not receive the photos of another event.
    for (const auto &event : store_.events())
    {
        if (event.id != store_.currentEventId())
        {
            forgetUploads(store_.eventFolder(event.id), removed);
        }
    }
}

void BoxController::forgetInOpenEvent()
{
    if (not forget_targets_.empty())
    {
        forgetUploads(store_.eventFolder(), forget_targets_);
        forget_targets_.clear();
    }
}

exec::task<BoxController::Outcome> BoxController::switchEventNow(std::string id, BrokenFile broken)
{
    if (auto switched = store_.switchEvent(id, broken); not switched)
    {
        co_return std::move(switched.error());
    }
    publishSnapshot({});
    co_return co_await replaceDevices();
}

exec::task<BoxController::Outcome> BoxController::createEventNow(std::string name,
                                                                 std::optional<std::chrono::year_month_day> date,
                                                                 BrokenFile broken)
{
    if (auto created = store_.createEvent(std::move(name), date, broken); not created)
    {
        co_return std::move(created.error());
    }
    publishSnapshot({});
    co_return co_await replaceDevices();
}

exec::task<BoxController::Outcome> BoxController::replaceDevices()
{
    // The box lets go first, so the old devices stop before the new ones take their port and folder.
    if (not co_await detach())
    {
        co_return std::nullopt;
    }
    cutPresses(devices_);
    forgetDeviceRows();
    // Nobody may cut this short, because a device must never be dropped without its shutdown.
    co_await stdexec::write_env(shutDownDevices(std::exchange(devices_, BuiltDevices{})),
                                stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}});
    // The old storage held the queue until now, and the new one reads it next.
    forgetInOpenEvent();
    // A shutdown that began meanwhile must not get devices it never sees.
    if (stopping_)
    {
        co_return std::nullopt;
    }
    // The event may be another one by now.
    loadEventFonts();
    try
    {
        devices_ = options_.build_devices(context());
        followStatusOf(devices_);
        auto prepared = prepare(devices_);
        warnUnknownTriggers(prepared.config, devices_);
        auto buzzers = prepared.config.buzzers;
        // Applied while the box is paused and idle, so the first session on the new devices runs the new event.
        photobox_->configure(std::move(prepared.config));
        photobox_->attachDevices(devices_.services(buzzers));
        connectPresses(devices_);
        giveCameraItsValues();
        buzzer_sessions_ = std::move(buzzers);
        publishSnapshot(prepared.problems);
        co_return std::move(prepared.problems);
    }
    catch (...)
    {
        // The box must not stay paused for good, so it gets whatever devices there are, with the event the store
        // now names as far as it can be prepared, and buzzers that start sessions again.
        LOG_ERROR(logger_box(), "The devices could not be set up again: {}", describeError(std::current_exception()));
        try
        {
            auto prepared = prepare(devices_);
            auto buzzers = prepared.config.buzzers;
            photobox_->configure(std::move(prepared.config));
            // The lights then follow the new event's buzzers, and the camera gets its values.
            buzzer_sessions_ = std::move(buzzers);
            giveCameraItsValues();
        }
        catch (...)
        {
            LOG_ERROR(logger_box(), "The event could not be prepared either, so the box keeps the one it had");
        }
        photobox_->attachDevices(devices_.services(buzzer_sessions_));
        connectPresses(devices_);
        throw;
    }
}

namespace
{
// How long each step of a listing may wait on CUPS or the printer, such as connecting. A whole listing takes a few
// of these at most, and a shutdown ends it at once.
constexpr std::chrono::seconds kPrinterAnswer{5};
} // namespace

QueuesSender BoxController::printerQueues()
{
    return scope_.nest(stdexec::schedule(options_.settings_thread) | stdexec::then([this] {
                           if (options_.list_printers)
                           {
                               return options_.list_printers();
                           }
                           return listCupsQueues(kPrinterAnswer, listing_stop_.get_token());
                       }));
}

PaperSender BoxController::paperSizes(std::string destination)
{
    return scope_.nest(stdexec::schedule(options_.settings_thread) |
                       stdexec::then([this, destination = std::move(destination)] {
                           if (options_.list_paper)
                           {
                               return options_.list_paper(destination);
                           }
                           return listPaperSizes(destination, kPrinterAnswer, listing_stop_.get_token());
                       }));
}

namespace
{
// What belongs to the event travels with its folder, and what belongs to the box stays with the box.
std::pair<std::filesystem::path, std::filesystem::path> importTarget(ImportPlace place,
                                                                     const std::filesystem::path &event_folder,
                                                                     const std::filesystem::path &data_folder)
{
    switch (place)
    {
    case ImportPlace::Templates:
        return {"templates", event_folder};
    case ImportPlace::Certificates:
        return {"certificates", data_folder};
    case ImportPlace::Fonts:
        return {"fonts", event_folder};
    }
    return {"templates", event_folder};
}
} // namespace

ImportSender BoxController::importFile(std::filesystem::path source, ImportPlace place)
{
    return scope_.nest(
        stdexec::schedule(options_.settings_thread) |
        stdexec::then([this, source = std::move(source), place]() -> std::expected<std::filesystem::path, std::string> {
            const auto [folder_name, base] = importTarget(place, store_.eventFolder(), options_.data_folder);
            auto imported = Pbox::importFile(source, base / folder_name);
            if (not imported)
            {
                LOG_WARNING(logger_box(), "A picked file could not be copied: {}", imported.error());
                return std::unexpected(std::move(imported.error()));
            }
            LOG_INFO(logger_box(), "Copied {} to {}", source.string(), (folder_name / *imported).string());
            if (place == ImportPlace::Fonts)
            {
                // Refused here, so the admin never reports a font that would draw nothing.
                const auto copy = base / folder_name / *imported;
                if (const auto family = registerCollageFont(copy); not family)
                {
                    LOG_WARNING(logger_box(), "A picked font was refused: {}", family.error());
                    std::error_code error;
                    std::filesystem::remove(copy, error);
                    return std::unexpected(family.error());
                }
                known_fonts_.insert(copy);
            }
            return folder_name / *imported;
        }));
}

ShutdownSender BoxController::shutdown()
{
    // Listings queued on the settings thread run before the shutdown there, so they are told to stop from here.
    listing_stop_.request_stop();
    // A shutdown must always finish, so it ignores the caller's stop.
    // A failure leaves devices running, so the destructor ends the program then, as it must.
    // It runs on the settings thread, where the devices live, so it only ever meets a change while that waits.
    return stdexec::write_env(stdexec::starts_on(options_.settings_thread, shutDownAll()) |
                                  stdexec::upon_error([](std::exception_ptr error) noexcept {
                                      LOG_CRITICAL(
                                          logger_box(), "The box could not shut down: {}", describeError(error));
                                  }) |
                                  stdexec::upon_stopped([]() noexcept {}),
                              stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}});
}

exec::task<void> BoxController::shutDownAll()
{
    // A second shutdown() finds nothing left to stop.
    if (shut_down_)
    {
        co_return;
    }
    stopping_ = true;
    cutPresses(devices_);
    // The devices are about to stop, so the status page must not read them any more.
    forgetDeviceRows();
    co_await photobox_->shutdown();
    // A change that waited for the box ended with it, so the scope empties now.
    scope_.request_stop();
    co_await scope_.on_empty();
    co_await shutDownDevices(std::move(devices_));
    // A removal that a shutdown overtook still counts, because it is saved.
    forgetInOpenEvent();
    shut_down_ = true;
}

DeviceContext BoxController::context() const
{
    return {.box = store_.box(),
            .event_folder = store_.eventFolder(),
            .event_id = store_.currentEventId(),
            .printer_thread = options_.printer_thread,
            .storage_thread = options_.storage_thread,
            .data_folder = options_.data_folder};
}

void BoxController::loadEventFonts()
{
    // A folder that cannot be listed is the same as an empty one, because a font must never hold up the box.
    std::error_code error;
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator file{store_.eventFolder() / "fonts", error}, end;
         not error and file != end;
         file.increment(error))
    {
        files.push_back(file->path());
    }
    // Which file wins when two bring the same family must not depend on the folder's order.
    std::ranges::sort(files);
    for (const auto &file : files)
    {
        if (not known_fonts_.insert(file).second)
        {
            continue;
        }
        if (const auto family = registerCollageFont(file); family)
        {
            LOG_INFO(logger_box(), "Collages know the font '{}'", *family);
        }
        else
        {
            LOG_WARNING(logger_box(), "A font was left out: {}", family.error());
        }
    }
}

PreparedEvent BoxController::prepare(const BuiltDevices &devices) const
{
    auto prepared = toPhotoboxConfig(store_.event(), store_.eventFolder(), options_.preview_size);
    for (const auto &problem : prepared.problems)
    {
        LOG_WARNING(logger_box(), "Settings: {}", describe(problem));
    }
    // The Wi-Fi belongs to the box, not the event, so every config gets it again.
    prepared.config.wifi_join = devices.wifi_join;
    // A session may name a buzzer the box does not have, and that one starts nothing.
    for (const auto &[id, buzzer] : devices.buzzers)
    {
        const auto session = prepared.config.buzzers.find(id);
        if (session != prepared.config.buzzers.end())
        {
            std::ranges::find(prepared.config.sessions, session->second, &SessionDescription::id)->has_buzzer = true;
        }
    }
    return prepared;
}

void BoxController::connectPresses(BuiltDevices &devices)
{
    for (auto &[id, buzzer] : devices.buzzers)
    {
        buzzer->setPressObserver([this, id] {
            if (not stopping_)
            {
                photobox_->pressBuzzer(id);
            }
        });
    }
}

void BoxController::cutPresses(BuiltDevices &devices)
{
    for (auto &[id, buzzer] : devices.buzzers)
    {
        buzzer->setPressObserver({});
    }
}

void BoxController::warnUnknownTriggers(const PhotoboxConfig &config, const BuiltDevices &devices) const
{
    for (const auto &[buzzer_id, session_id] : config.buzzers)
    {
        if (std::ranges::none_of(devices.buzzers, [&](const auto &entry) { return entry.first == buzzer_id; }))
        {
            LOG_WARNING(logger_box(),
                        "Settings: the session {} lists the buzzer {}, which is not a working buzzer",
                        session_id,
                        buzzer_id);
        }
    }
}

void BoxController::giveCameraItsValues()
{
    // A camera applies these on every connect and right away when it is connected already.
    if (options_.camera_settings != nullptr)
    {
        options_.camera_settings->setDesiredSettings(store_.event().camera);
    }
}

std::vector<DeviceStatus> BoxController::status() const
{
    const std::scoped_lock lock{status_mutex_};
    auto rows = rows_;
    if (storage_for_status_ != nullptr)
    {
        const auto backlog = storage_for_status_->backlog();
        for (auto &row : rows)
        {
            const auto waiting = backlog.find(row.name);
            if (row.kind == DeviceKind::StorageTarget and waiting != backlog.end() and waiting->second > 0)
            {
                row.detail = std::format("{} Fotos warten", waiting->second);
                row.waiting = waiting->second;
            }
        }
        // The camera keeps no copy, so this is the one thing an operator must not miss.
        if (storage_for_status_->savesFailing())
        {
            rows.push_back({.name = "Event-Ordner",
                            .kind = DeviceKind::LocalFolder,
                            .health = DeviceHealth::Error,
                            .detail = "Das neueste Foto wurde nicht gespeichert. Ist der Speicher voll oder der "
                                      "USB-Stick weg?"});
        }
    }
    return rows;
}

namespace
{
constexpr int kPreviewLongestSide{800};

std::expected<EncodedImage, std::string> previewOf(const CollageSettings &collage,
                                                   const std::filesystem::path &event_folder)
{
    auto loaded = CollageTemplate::load(event_folder / collage.template_file);
    if (not loaded.has_value())
    {
        return std::unexpected(std::move(loaded.error()));
    }
    auto slots = loaded->slots(collage.slots);
    if (not slots.has_value())
    {
        return std::unexpected(std::move(slots.error()));
    }
    try
    {
        const auto print_size = loaded->printSize();
        const auto size = previewSize(print_size, kPreviewLongestSide);
        const double scale = static_cast<double>(size.width) / print_size.width;
        std::vector<SlotPhoto> photos;
        for (std::uint32_t i = 0; i < slots->size(); ++i)
        {
            const auto &slot = (*slots)[i];
            // At the size it shows at, so a preview takes no longer than it has to.
            const Size pattern{std::max(1, static_cast<int>(slot.size.width * scale)),
                               std::max(1, static_cast<int>(slot.size.height * scale))};
            photos.push_back({.slot_id = slot.id, .jpeg = encodeJpeg(makeTestPattern(pattern, i + 1).view())});
        }
        return renderCollagePreview(*loaded, photos, size);
    }
    catch (const std::exception &error)
    {
        return std::unexpected(std::string{error.what()});
    }
}
} // namespace

SlotsSender BoxController::templateSlots(std::filesystem::path relative)
{
    return scope_.nest(
        stdexec::schedule(options_.settings_thread) |
        stdexec::then([this, relative = std::move(relative)]() -> std::expected<std::vector<std::string>, std::string> {
            const auto loaded = CollageTemplate::load(store_.eventFolder() / relative);
            if (not loaded.has_value())
            {
                return std::unexpected(loaded.error());
            }
            return loaded->slotIds();
        }));
}

PreviewSender BoxController::previewCollage(CollageSettings collage)
{
    return scope_.nest(
        stdexec::schedule(options_.settings_thread) |
        stdexec::then([this, collage = std::move(collage)] { return previewOf(collage, store_.eventFolder()); }));
}

CameraSettings *BoxController::cameraSettings() const
{
    return options_.camera_settings;
}

void BoxController::resend(std::string target_id)
{
    // The rows' lock also guards the storage's lifetime, because it is let go of before the storage stops.
    const std::scoped_lock lock{status_mutex_};
    if (storage_for_status_ != nullptr)
    {
        storage_for_status_->resend(std::move(target_id));
    }
}

void BoxController::setStatusObserver(std::move_only_function<void()> changed)
{
    const std::scoped_lock lock{status_observer_mutex_};
    status_observer_ = std::move(changed);
}

void BoxController::followStatusOf(BuiltDevices &devices)
{
    std::uint64_t generation{0};
    {
        const std::scoped_lock lock{status_mutex_};
        generation = ++rows_generation_;
        rows_.resize(1);
        const auto &box = store_.box();
        if (devices.printer != nullptr)
        {
            rows_.push_back({.name = "printer", .kind = DeviceKind::Printer});
        }
        for (const auto &target : box.storage)
        {
            const bool left_out = std::ranges::any_of(devices.left_out, [&](const DeviceStatus &row) {
                return row.kind == DeviceKind::StorageTarget and row.name == target.id;
            });
            if (not left_out)
            {
                rows_.push_back({.name = target.id, .kind = DeviceKind::StorageTarget, .health = DeviceHealth::Ok});
            }
        }
        if (devices.share != nullptr and box.phone_download.has_value())
        {
            rows_.push_back({.name = "phone_download",
                             .kind = DeviceKind::PhoneDownload,
                             .health = DeviceHealth::Ok,
                             .detail = box.phone_download->address});
        }
        for (const auto &[id, buzzer] : devices.buzzers)
        {
            rows_.push_back({.name = id, .kind = DeviceKind::Buzzer});
        }
        if (devices.camera_light != nullptr)
        {
            rows_.push_back({.name = devices.camera_light_id, .kind = DeviceKind::CameraLight});
        }
        std::ranges::copy(devices.left_out, std::back_inserter(rows_));
        storage_for_status_ = devices.storage.get();
    }
    // Each device reports its current health at once and then every change, from its own thread.
    if (devices.printer != nullptr)
    {
        devices.printer->setHealthObserver(
            [this, generation](DeviceHealth health) { setHealth(generation, "printer", DeviceKind::Printer, health); });
    }
    for (auto &[id, buzzer] : devices.buzzers)
    {
        buzzer->setHealthObserver(
            [this, generation, id](DeviceHealth health) { setHealth(generation, id, DeviceKind::Buzzer, health); });
    }
    if (devices.camera_light != nullptr)
    {
        devices.camera_light->setHealthObserver([this, generation, id = devices.camera_light_id](DeviceHealth health) {
            setHealth(generation, id, DeviceKind::CameraLight, health);
        });
    }
    statusChanged();
}

void BoxController::forgetDeviceRows()
{
    {
        const std::scoped_lock lock{status_mutex_};
        ++rows_generation_;
        rows_.resize(1);
        storage_for_status_ = nullptr;
    }
    statusChanged();
}

void BoxController::setHealth(std::uint64_t generation, const std::string &name, DeviceKind kind, DeviceHealth health)
{
    {
        const std::scoped_lock lock{status_mutex_};
        if (generation != rows_generation_)
        {
            return;
        }
        const auto row = std::ranges::find_if(
            rows_, [&](const DeviceStatus &entry) { return entry.kind == kind and entry.name == name; });
        if (row == rows_.end() or row->health == health)
        {
            return;
        }
        row->health = health;
    }
    statusChanged();
}

void BoxController::statusChanged()
{
    const std::scoped_lock lock{status_observer_mutex_};
    if (status_observer_)
    {
        status_observer_();
    }
}

void BoxController::publishSnapshot(std::vector<SettingsProblem> problems)
{
    auto events = store_.events();
    std::ranges::copy(store_.problems(), std::back_inserter(problems));
    const std::scoped_lock lock{snapshot_mutex_};
    snapshot_ = {.box = store_.box(),
                 .event = store_.event(),
                 .event_id = store_.currentEventId(),
                 .events = std::move(events),
                 .problems = std::move(problems),
                 .box_broken = store_.boxBroken(),
                 .event_broken = store_.eventBroken(),
                 .menu_pin = store_.menuPin()};
}
} // namespace Pbox
