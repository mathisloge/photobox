// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/BoxController.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <iterator>
#include <stop_token>
#include <utility>
#include <Pbox/Core/Describe.hpp>
#include <Pbox/Devices/Cups/Queues.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Storage/EventStorage.hpp>
#include <boost/scope/scope_exit.hpp>

DEFINE_LOGGER(box);

namespace Pbox
{
namespace
{
SettingsProblem busyProblem()
{
    return {.file = {},
            .line = std::nullopt,
            .field = {},
            .message = "another change is still being applied, try again once it is done"};
}

// The member holds a channel only while the device does not, so it takes the device's channel back first.
void takeBack(WarningSource *device, WarningChannel &kept)
{
    if (device != nullptr and not kept.open())
    {
        kept = device->useWarningChannel({});
    }
}

// Hands the device its channel while it should hold one. Otherwise the channel and its warnings go.
void route(WarningSource *device, WarningChannel &kept, bool holds, Photobox &box)
{
    takeBack(device, kept);
    if (device == nullptr or not holds)
    {
        kept = {};
        return;
    }
    if (not kept.open())
    {
        kept = box.openWarningChannel();
    }
    // The same channel comes back with the same set, so guests see nothing change.
    kept = device->useWarningChannel(std::move(kept));
}
} // namespace

BoxController::BoxController(BoxControllerOptions options)
    : options_{std::move(options)}
    , store_{options_.data_folder}
    , requests_{requestOptions(), fonts_}
{
    // Mistakes in the files never stop the box. The admin shows them, and the log keeps them.
    for (const auto &problem : store_.problems())
    {
        LOG_WARNING(logger_box(), "Settings: {}", describe(problem));
    }
    LOG_INFO(logger_box(), "Running the event '{}'", store_.currentEventId());
    fonts_.load(store_.eventFolder());
    devices_ = options_.build_devices(context());
    try
    {
        auto prepared = prepare(devices_);
        warnUnknownTriggers(prepared.config, devices_);
        giveCameraItsValues();
        buzzer_sessions_ = prepared.config.buzzers;
        prints_ = prepared.prints;
        device_status_.follow(devices_, store_.box());
        photobox_.emplace(options_.runtime,
                          PhotoboxDevices{.camera = options_.camera,
                                          .services = devices_.services(buzzer_sessions_),
                                          .wall_clock = options_.wall_clock},
                          std::move(prepared.config));
        routeWarnings();
        // The camera's health is the box's to know, so its row follows the box.
        photobox_->addObserver(
            [this](const GuestState &state) { device_status_.setCameraHealth(state.camera_health); });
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

DeviceStatusBoard &BoxController::deviceStatus()
{
    return device_status_;
}

AdminRequests &BoxController::adminRequests()
{
    return requests_;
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

stdexec::task<std::vector<SettingsProblem>> BoxController::exclusive(stdexec::task<Outcome> change)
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
    busy_ = true;
    // Cleared on every way out, and before the caller hears of it. A task's frame ends before it reports a value, a
    // failure or a stop ([task.promise]). Each co_await comes back to the settings thread first ([exec.affine]), so
    // the frame ends there too. This holds because every caller starts exclusive() on the settings thread.
    const boost::scope::scope_exit clear_busy{[this] { busy_ = false; }};
    auto outcome = co_await std::move(change);
    if (not outcome.has_value())
    {
        co_await stdexec::just_stopped();
    }
    co_return std::move(*outcome);
}

stdexec::task<BoxController::Outcome> BoxController::applyEventNow(EventSettings event, BrokenFile broken)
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
    // The warnings follow the saved settings at once, even while a session still runs on the old ones.
    prints_ = prepared.prints;
    routeWarnings();
    // The lights follow each buzzer's session, so new triggers hand the same devices back with new links.
    if (buzzers != buzzer_sessions_)
    {
        if (not co_await stdexec::stopped_as_optional(photobox_->detachDevices()) or stopping_)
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
    // The camera takes this one alone, so the toggle must not rebuild storage, printer and uploads.
    box.keep_photos_on_camera = false;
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

stdexec::task<BoxController::Outcome> BoxController::applyBoxNow(BoxSettings box, BrokenFile broken)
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
        giveCameraItsValues();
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

stdexec::task<BoxController::Outcome> BoxController::switchEventNow(std::string id, BrokenFile broken)
{
    if (auto switched = store_.switchEvent(id, broken); not switched)
    {
        co_return std::move(switched.error());
    }
    publishSnapshot({});
    co_return co_await replaceDevices();
}

stdexec::task<BoxController::Outcome> BoxController::createEventNow(std::string name,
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

stdexec::task<BoxController::Outcome> BoxController::replaceDevices()
{
    // The box lets go first, so the old devices stop before the new ones take their port and folder.
    if (not co_await stdexec::stopped_as_optional(photobox_->detachDevices()))
    {
        co_return std::nullopt;
    }
    cutPresses(devices_);
    device_status_.forget();
    takeWarningsBack();
    // Nobody may cut this short, because a device must never be dropped without its shutdown.
    co_await stdexec::unstoppable(shutDownDevices(std::exchange(devices_, BuiltDevices{})));
    // The old storage held the queue until now, and the new one reads it next.
    forgetInOpenEvent();
    // A shutdown that began meanwhile must not get devices it never sees.
    if (stopping_)
    {
        co_return std::nullopt;
    }
    // The event may be another one by now.
    fonts_.load(store_.eventFolder());
    try
    {
        devices_ = options_.build_devices(context());
        device_status_.follow(devices_, store_.box());
        auto prepared = prepare(devices_);
        warnUnknownTriggers(prepared.config, devices_);
        auto buzzers = prepared.config.buzzers;
        // Applied while the box is paused and idle, so the first session on the new devices runs the new event.
        photobox_->configure(std::move(prepared.config));
        photobox_->attachDevices(devices_.services(buzzers));
        connectPresses(devices_);
        giveCameraItsValues();
        buzzer_sessions_ = std::move(buzzers);
        prints_ = prepared.prints;
        // The new devices take over the channels, and their first sets replace the old devices' last ones.
        routeWarnings();
        publishSnapshot(prepared.problems);
        co_return std::move(prepared.problems);
    }
    catch (...)
    {
        // The box must not stay paused for good, so it gets whatever devices there are, with the event the store
        // now names as far as it can be prepared, and buzzers that start sessions again.
        LOG_ERROR(logger_box(), "The devices could not be set up again: {}", describe(std::current_exception()));
        try
        {
            auto prepared = prepare(devices_);
            auto buzzers = prepared.config.buzzers;
            photobox_->configure(std::move(prepared.config));
            // The lights then follow the new event's buzzers, and the camera gets its values.
            buzzer_sessions_ = std::move(buzzers);
            prints_ = prepared.prints;
            giveCameraItsValues();
        }
        catch (...)
        {
            LOG_ERROR(logger_box(), "The event could not be prepared either, so the box keeps the one it had");
        }
        photobox_->attachDevices(devices_.services(buzzer_sessions_));
        connectPresses(devices_);
        // A kind left without a device loses its warnings, and the others go on showing theirs.
        routeWarnings();
        throw;
    }
}

namespace
{
// How long each step of a listing may wait on CUPS or the printer, such as connecting. A whole listing takes a few
// of these at most, and a shutdown ends it at once.
constexpr std::chrono::seconds kPrinterAnswer{5};
} // namespace

AdminRequestsOptions BoxController::requestOptions()
{
    AdminRequestsOptions requests{.settings_thread = options_.settings_thread,
                                  .data_folder = options_.data_folder,
                                  .event_folder = [this] { return store_.eventFolder(); },
                                  .list_printers = {},
                                  .list_paper = {}};
    // Tests list their own, which answer at once and need no stop.
    if (options_.list_printers)
    {
        requests.list_printers = [list = options_.list_printers](std::stop_token) { return list(); };
    }
    else
    {
        requests.list_printers = [](std::stop_token stop) { return listCupsQueues(kPrinterAnswer, std::move(stop)); };
    }
    if (options_.list_paper)
    {
        requests.list_paper = [list = options_.list_paper](const std::string &destination, std::stop_token) {
            return list(destination);
        };
    }
    else
    {
        requests.list_paper = [](const std::string &destination, std::stop_token stop) {
            return listPaperSizes(destination, kPrinterAnswer, std::move(stop));
        };
    }
    return requests;
}

ShutdownSender BoxController::shutdown()
{
    // Listings queued on the settings thread run before the shutdown there, so they are told to stop from here.
    auto requests_done = requests_.shutdown();
    // A shutdown must always finish, so it ignores the caller's stop.
    // A failure leaves devices running, so the destructor ends the program then, as it must.
    // It runs on the settings thread, where the devices live, so it only ever meets a change while that waits.
    return stdexec::unstoppable(stdexec::starts_on(options_.settings_thread, shutDownAll(std::move(requests_done))) |
                                stdexec::upon_error([](std::exception_ptr error) noexcept {
                                    LOG_CRITICAL(logger_box(), "The box could not shut down: {}", describe(error));
                                }) |
                                stdexec::upon_stopped([]() noexcept {}));
}

stdexec::task<void> BoxController::shutDownAll(ShutdownSender requests_done)
{
    // A second shutdown() finds nothing left to stop.
    if (shut_down_)
    {
        co_return;
    }
    stopping_ = true;
    cutPresses(devices_);
    // The devices are about to stop, so the status page must not read them any more.
    device_status_.forget();
    co_await photobox_->shutdown();
    // A change that waited for the box ended with it, so the scope empties now.
    scope_.request_stop();
    co_await scope_.on_empty();
    co_await std::move(requests_done);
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
        options_.camera_settings->setKeepPhotosOnCamera(store_.box().keep_photos_on_camera);
    }
}

CameraSettings *BoxController::cameraSettings() const
{
    return options_.camera_settings;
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

void BoxController::takeWarningsBack()
{
    takeBack(devices_.printer.get(), printer_warnings_);
    takeBack(devices_.storage.get(), storage_warnings_);
}

void BoxController::routeWarnings()
{
    // The storage always concerns guests. The printer only does while a session prints.
    route(devices_.storage.get(), storage_warnings_, true, *photobox_);
    route(devices_.printer.get(), printer_warnings_, prints_, *photobox_);
}
} // namespace Pbox
