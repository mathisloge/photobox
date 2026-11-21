// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Core/Photobox.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <ranges>
#include <string_view>
#include <utility>
#include <Pbox/Core/Describe.hpp>
#include <Pbox/Core/Stops.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(photobox);

namespace Pbox
{
namespace
{
// How often a waiting detach looks whether the box became quiet.
constexpr std::chrono::milliseconds kQuietCheck{100};

// A failing step must not take the whole box down, so errors are logged and
// the box stays where it is.
auto logErrors()
{
    return stdexec::upon_error([](std::exception_ptr error) noexcept {
        LOG_ERROR(logger_photobox(), "A step of the box failed: {}", describe(error));
    });
}
} // namespace

/**
 * Everything one running session owns.
 *
 * The session's timers and coroutines run in the box's scope, but under this
 * host's own stop source, so they can be stopped when the session ends without
 * stopping the box. Shutting the box down stops them as well. The host, and
 * with it the session, lives until all of that work is done.
 */
class Photobox::SessionHost final : public SessionContext
{
  public:
    SessionHost(Photobox &box,
                SessionTimings timings,
                std::string session_id,
                std::chrono::system_clock::time_point started)
        : box_{box}
        , timings_{timings}
        , session_id_{std::move(session_id)}
        , started_{started}
        , box_stopped_{box.scope_.get_stop_token(), ForwardStop{&stop_}}
    {}

    Runtime runtime() const override
    {
        return box_.runtime_;
    }

    Camera &camera() override
    {
        return box_.camera_;
    }

    bool cameraReady() const override
    {
        return box_.state_.camera_health == DeviceHealth::Ok;
    }

    const SessionTimings &timings() const override
    {
        return timings_;
    }

    stdexec::task<EncodedImage> keep(EncodedImage image, std::optional<RawPhoto> raw, std::string part) override
    {
        if (box_.services_.storage == nullptr)
        {
            co_return image;
        }
        // Ending the session must not cut the write short.
        auto kept = co_await stdexec::unstoppable(box_.services_.storage->keep(
            std::move(image),
            std::move(raw),
            PhotoName{.session_id = session_id_, .started = started_, .part = std::move(part)}));
        // The task resumes on the core, so the page is only ever touched there.
        if (kept.file.has_value())
        {
            share(std::move(*kept.file));
        }
        // Checked here as well, so guests see a full disk with the photo that filled it.
        box_.checkSpace();
        co_return std::move(kept.image);
    }

    /// The page guests download this session's photos from, once it kept one.
    const std::optional<SharePage> &page() const noexcept
    {
        return page_;
    }

    bool sharing() const override
    {
        return page_.has_value();
    }

    bool canPrint() const override
    {
        return box_.services_.printer != nullptr;
    }

    void print(PrintJob job) override
    {
        box_.handlePrint(std::move(job));
    }

    void after(std::chrono::milliseconds delay, std::move_only_function<void()> action) override
    {
        spawn(box_.runtime_.core.schedule_after(delay) | stdexec::then([this, action = std::move(action)]() mutable {
                  if (not ended_)
                  {
                      action();
                  }
              }));
    }

    void run(stdexec::task<void> work) override
    {
        // Started on the core, so the coroutine resumes there after every await.
        spawn(stdexec::starts_on(box_.runtime_.core, std::move(work)));
    }

    void publish(SessionView view) override
    {
        if (not ended_)
        {
            box_.sessionPublished(std::move(view));
        }
    }

    std::uint64_t deliverPreview(PixelBuffer image) override
    {
        return ended_ ? 0 : box_.deliverPreview(std::move(image));
    }

    void finish() override
    {
        if (not std::exchange(ended_, true))
        {
            stop_.request_stop();
            box_.sessionFinished(*this);
        }
    }

    bool ended() const noexcept override
    {
        return ended_;
    }

    bool done() const noexcept
    {
        return ended_ and pending_ == 0;
    }

    ~SessionHost() override
    {
        // The session goes first, while the stop source it may still refer to exists.
        session.reset();
    }

    std::unique_ptr<Session> session;

  private:
    // Keeping a photo never fails, so a share that throws only costs the download.
    void share(std::string file) noexcept
    {
        if (box_.services_.share == nullptr)
        {
            return;
        }
        try
        {
            // The page only counts once it holds a file, so a failed add never offers an empty page.
            auto page = page_.has_value() ? *page_ : box_.services_.share->newPage();
            box_.services_.share->add(page.id, std::move(file));
            page_ = std::move(page);
        }
        catch (...)
        {
            LOG_ERROR(logger_photobox(), "A photo could not be shared: {}", describe(std::current_exception()));
        }
    }

    template <class Sender>
    void spawn(Sender sender)
    {
        ++pending_;
        // Every piece of work reports back on the core, where the count lives.
        // Once the box shuts down, the hop is skipped and the box clears all
        // hosts itself when its scope is empty.
        box_.scope_.spawn(
            stdexec::write_env(std::move(sender), stdexec::prop{stdexec::get_stop_token, stop_.get_token()}) |
            stdexec::then([]() noexcept { return false; }) | stdexec::upon_stopped([]() noexcept { return false; }) |
            stdexec::upon_error([](std::exception_ptr error) noexcept {
                LOG_ERROR(logger_photobox(), "A session step failed: {}", describe(error));
                return true;
            }) |
            stdexec::continues_on(box_.runtime_.core) |
            stdexec::then([this](bool failed) noexcept { workDone(failed); }));
    }

    void workDone(bool failed)
    {
        --pending_;
        if (failed)
        {
            finish();
        }
        // The scope destroys this piece of work only after this returns.
        // exec::async_scope deletes the operation inside the final set_value.
        // That work may still own values that belong to the session, such as
        // an after() action or the arguments of a task that never started.
        // Retiring later keeps the host and its session alive until then.
        box_.retireLater(*this);
    }

    Photobox &box_;
    SessionTimings timings_;
    std::string session_id_;
    std::chrono::system_clock::time_point started_;
    stdexec::inplace_stop_source stop_;
    stdexec::inplace_stop_callback<ForwardStop> box_stopped_;
    bool ended_{false};
    std::size_t pending_{0};
    std::optional<SharePage> page_;
};

Photobox::Photobox(Runtime runtime, PhotoboxDevices devices, PhotoboxConfig config)
    : runtime_{runtime}
    , camera_{devices.camera}
    , services_{std::move(devices.services)}
    , lights_{std::in_place, services_.buzzers, services_.camera_light}
    , wall_clock_{std::move(devices.wall_clock)}
    , config_{std::move(config)}
{
    state_.sessions = config_.sessions;
    state_.look = config_.look;
    // Nothing else runs yet, so the lights may start from the first state here.
    lights_->apply(state_);
    // The camera reports right away and then from its own thread. Once the box
    // shuts down, late reports start nothing.
    camera_.setHealthObserver([this](DeviceHealth health) {
        if (not stopping_)
        {
            onCore([this, health] { handleHealth(health); });
        }
    });
    // Nothing else runs yet, so the services may be read here as on the core.
    followSpace();
    followWarnings();
}

Photobox::~Photobox()
{
    if (not shut_down_)
    {
        std::fputs("Photobox destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

template <class Function>
void Photobox::onCore(Function function)
{
    scope_.spawn(stdexec::schedule(runtime_.core) | stdexec::then(std::move(function)) | logErrors());
}

void Photobox::startSession(std::string session_id)
{
    onCore([this, id = std::move(session_id)] { startOrHandOver(id); });
}

void Photobox::press()
{
    onCore([this] {
        if (current_ != nullptr)
        {
            current_->session->press();
        }
    });
}

void Photobox::trigger(std::string session_id)
{
    onCore([this, id = std::move(session_id)] { handleTrigger(id); });
}

void Photobox::pressBuzzer(std::string buzzer_id)
{
    onCore([this, id = std::move(buzzer_id)] {
        const auto it = config_.buzzers.find(id);
        if (it == config_.buzzers.end())
        {
            LOG_INFO(logger_photobox(), "The buzzer '{}' starts no session, so its press is ignored", id);
            return;
        }
        handleTrigger(it->second);
    });
}

void Photobox::handleTrigger(const std::string &session_id)
{
    if (current_ != nullptr and state_.active_session == session_id and current_->session->press())
    {
        return;
    }
    startOrHandOver(session_id);
}

void Photobox::configure(PhotoboxConfig config)
{
    onCore([this, config = std::move(config)]() mutable {
        if (current_ == nullptr)
        {
            applyConfig(std::move(config));
            publish();
        }
        else
        {
            pending_config_ = std::move(config);
        }
    });
}

void Photobox::applyConfig(PhotoboxConfig config)
{
    // The guests of another event should not find these photos on the screen.
    if (config.event_id != config_.event_id)
    {
        state_.recent_preview_ids.clear();
    }
    config_ = std::move(config);
    state_.sessions = config_.sessions;
    state_.look = config_.look;
    // Whether the printer's warnings show may have changed. The callers publish.
    mergeWarnings();
}

void Photobox::addObserver(StateObserver observer)
{
    onCore([this, observer = std::move(observer)]() mutable {
        if (observer)
        {
            observer(state_);
            observers_.push_back(std::move(observer));
        }
    });
}

void Photobox::setPreviewObserver(PreviewObserver observer)
{
    onCore([this, observer = std::move(observer)]() mutable { preview_observer_ = std::move(observer); });
}

SessionTimings Photobox::timings() const
{
    return {.countdown = config_.countdown,
            .preview_duration = config_.preview_duration,
            .download_duration = config_.download_duration,
            .capture_timeout = config_.capture_timeout,
            .camera_recovery_timeout = config_.camera_recovery_timeout,
            .preview_size = config_.preview_size};
}

bool Photobox::canStart(const std::string &session_id) const
{
    const bool known =
        std::ranges::any_of(config_.sessions, [&](const SessionDescription &s) { return s.id == session_id; });
    // While the devices change, nothing new may start on the old ones. Nor while the admin works.
    return state_.camera_health == DeviceHealth::Ok and not state_.paused and not state_.held and known and
           config_.session_types.contains(session_id);
}

bool Photobox::quiet() const noexcept
{
    return state_.screen == GuestScreen::Idle and current_ == nullptr and hosts_.empty() and print_jobs_ == 0;
}

DetachSender Photobox::detachDevices()
{
    // Nested in the box's scope, so a shutdown stops the wait and never leaves it running.
    return scope_.nest(stdexec::starts_on(runtime_.core, detachWhenQuiet()));
}

stdexec::task<ServiceDevices> Photobox::detachWhenQuiet()
{
    if (not std::exchange(state_.paused, true))
    {
        publish();
    }
    // A session or a print job can end on many paths, so the box simply looks again now and then.
    while (not quiet())
    {
        const bool woke = co_await completed(runtime_.core.schedule_after(kQuietCheck));
        if (not woke)
        {
            // The box shuts down, so nothing here needs tidying up.
            co_await stdexec::just_stopped();
        }
    }
    // The lights go first, so nothing is shown any more on devices that are about to stop.
    lights_.emplace(std::vector<BuzzerLink>{}, nullptr);
    // The caller may stop the devices at once, so they must not call into the box any more. Their last warnings stay.
    unfollowSpace();
    unfollowWarnings();
    co_return std::exchange(services_, ServiceDevices{});
}

void Photobox::attachDevices(ServiceDevices next)
{
    onCore([this, next = std::move(next)]() mutable {
        // Built first, so a failure leaves the box paused without devices instead of half set up.
        LightDriver lights{next.buzzers, next.camera_light};
        // Devices that were never handed back must not reach the box once they are replaced.
        unfollowSpace();
        unfollowWarnings();
        services_ = std::move(next);
        // The last warnings stay until a new device reports. A place left without a device has nothing to warn about.
        if (services_.printer == nullptr)
        {
            keepWarnings(WarningPlace::Printer, {});
        }
        if (services_.storage == nullptr)
        {
            keepWarnings(WarningPlace::Storage, {});
        }
        mergeWarnings();
        lights_.emplace(std::move(lights));
        state_.paused = false;
        publish();
        followSpace();
        followWarnings();
    });
}

void Photobox::holdStarts(bool hold)
{
    onCore([this, hold] {
        if (std::exchange(state_.held, hold) != hold)
        {
            publish();
        }
    });
}

void Photobox::startOrHandOver(const std::string &session_id)
{
    if (current_ == nullptr)
    {
        handleStart(session_id);
    }
    else if (canStart(session_id))
    {
        handOver(session_id);
    }
}

void Photobox::handOver(const std::string &session_id)
{
    const auto revision = state_.revision;
    bool made_way{false};
    handing_over_ = true;
    try
    {
        made_way = current_->session->makeWay();
    }
    catch (...)
    {
        LOG_ERROR(logger_photobox(), "The running session failed to make way: {}", describe(std::current_exception()));
    }
    handing_over_ = false;
    // Only a session that finished has made way, whatever it returned.
    if (current_ != nullptr)
    {
        if (made_way)
        {
            LOG_ERROR(logger_photobox(), "A session made way but kept running, so '{}' does not start", session_id);
        }
        return;
    }
    handleStart(session_id);
    // Idle was held back for the next session. If nothing was shown since, guests see where the box is now.
    if (state_.revision == revision)
    {
        publish();
    }
}

void Photobox::handlePrint(PrintJob job)
{
    if (services_.printer == nullptr)
    {
        LOG_WARNING(logger_photobox(), "A session asked for prints, but no printer is set up");
        return;
    }
    // Counted until the job is done, so a detach never takes the printer away from counted copies.
    ++print_jobs_;
    try
    {
        // The job runs in the box's scope, so ending the session does not stop it. Shutting down does.
        scope_.spawn(services_.printer->print(std::move(job)) |
                     stdexec::upon_error([](std::exception_ptr error) noexcept {
                         LOG_ERROR(logger_photobox(), "A print job failed: {}", describe(error));
                     }) |
                     stdexec::upon_stopped([]() noexcept {
                         LOG_WARNING(logger_photobox(), "A print job was stopped before it reached the printer");
                     }) |
                     stdexec::continues_on(runtime_.core) | stdexec::then([this]() noexcept { --print_jobs_; }));
    }
    catch (...)
    {
        --print_jobs_;
        LOG_ERROR(logger_photobox(), "A print job failed: {}", describe(std::current_exception()));
    }
}

void Photobox::handleStart(const std::string &session_id)
{
    if (current_ != nullptr)
    {
        return;
    }
    if (state_.camera_health != DeviceHealth::Ok)
    {
        LOG_INFO(logger_photobox(), "Ignoring a start while the camera is not ready");
        return;
    }
    // A session started now would run on the devices that are about to go.
    if (state_.paused)
    {
        LOG_INFO(logger_photobox(), "Ignoring a start while the box changes its devices");
        return;
    }
    if (state_.held)
    {
        LOG_INFO(logger_photobox(), "Ignoring a start while the admin works");
        return;
    }
    const bool known =
        std::ranges::any_of(config_.sessions, [&](const SessionDescription &s) { return s.id == session_id; });
    const auto type = config_.session_types.find(session_id);
    if (not known or type == config_.session_types.end())
    {
        LOG_WARNING(logger_photobox(), "Ignoring the unknown session '{}'", session_id);
        return;
    }
    auto &host = *hosts_.emplace_back(std::make_unique<SessionHost>(*this, timings(), session_id, wall_clock_()));
    current_ = &host;
    state_.active_session = session_id;
    try
    {
        host.session = type->second(host);
        host.session->start();
    }
    catch (...)
    {
        // A session that cannot start must not leave the box stuck outside Idle.
        LOG_ERROR(
            logger_photobox(), "The session '{}' could not start: {}", session_id, describe(std::current_exception()));
        host.finish();
    }
}

void Photobox::handleHealth(DeviceHealth health)
{
    if (state_.camera_health == health)
    {
        return;
    }
    state_.camera_health = health;
    publish();
    if (current_ != nullptr)
    {
        if (health == DeviceHealth::Ok)
        {
            current_->session->cameraBack();
        }
        else
        {
            current_->session->cameraLost();
        }
    }
}

void Photobox::sessionPublished(SessionView view)
{
    // Only the box decides that it is idle, so a session cannot claim it.
    if (view.screen == GuestScreen::Idle)
    {
        LOG_ERROR(logger_photobox(), "A session tried to show the idle screen, which is ignored");
        return;
    }
    if (view.screen == GuestScreen::Presentation and view.preview_id.has_value())
    {
        rememberShot(*view.preview_id);
    }
    state_.screen = view.screen;
    state_.session = std::move(view);
    publish();
}

void Photobox::rememberShot(std::uint64_t preview_id)
{
    // The presentation is published again with each added copy, and it stays one photo.
    if (std::ranges::contains(state_.recent_preview_ids, preview_id))
    {
        return;
    }
    state_.recent_preview_ids.push_back(preview_id);
    if (state_.recent_preview_ids.size() > kRecentShots)
    {
        state_.recent_preview_ids.erase(state_.recent_preview_ids.begin());
    }
}

void Photobox::sessionFinished(SessionHost &host)
{
    if (current_ == &host)
    {
        current_ = nullptr;
        returnToIdle();
    }
    // Retired later, because the session may still be on the stack right now.
    retireLater(host);
}

void Photobox::retireLater(SessionHost &host)
{
    onCore([this, retired = &host] {
        const auto it = std::ranges::find_if(hosts_, [&](const auto &entry) { return entry.get() == retired; });
        if (it != hosts_.end())
        {
            retireIfDone(**it);
        }
    });
}

void Photobox::retireIfDone(SessionHost &host)
{
    if (not host.done())
    {
        return;
    }
    std::erase_if(hosts_, [&](const auto &entry) { return entry.get() == &host; });
}

std::uint64_t Photobox::deliverPreview(PixelBuffer image)
{
    const auto capture_id = next_capture_id_++;
    if (preview_observer_)
    {
        preview_observer_(Preview{.capture_id = capture_id, .image = std::move(image)});
    }
    return capture_id;
}

void Photobox::returnToIdle()
{
    state_.screen = GuestScreen::Idle;
    state_.active_session.reset();
    state_.session = {};
    if (pending_config_.has_value())
    {
        applyConfig(*std::exchange(pending_config_, std::nullopt));
    }
    if (not handing_over_)
    {
        publish();
    }
}

void Photobox::publish()
{
    // Only the presented session's own page is offered, and only once it holds a photo.
    state_.phone.reset();
    if (state_.screen == GuestScreen::Presentation and current_ != nullptr and current_->page().has_value())
    {
        state_.phone = PhoneOffer{.download_url = current_->page()->url, .wifi_join = config_.wifi_join};
    }
    lights_->apply(state_);
    ++state_.revision;
    for (const auto &observer : observers_)
    {
        observer(state_);
    }
}

void Photobox::checkSpace()
{
    // While the devices change, guests keep seeing the last warning.
    if (services_.storage == nullptr)
    {
        return;
    }
    const auto free_bytes = services_.storage->freeBytes();
    const bool saves_failing = services_.storage->savesFailing();
    std::optional<SpaceWarning> warning;
    if (saves_failing or (free_bytes.has_value() and *free_bytes < kLowSpaceBytes))
    {
        warning = SpaceWarning{.free_bytes = free_bytes.transform(
                                   [](std::uint64_t bytes) { return bytes / kFreeSpaceStep * kFreeSpaceStep; }),
                               .saves_failing = saves_failing};
    }
    if (warning == state_.space_warning)
    {
        return;
    }
    LOG_TRACE_L1(logger_photobox(),
                 "The space warning is now {}",
                 warning.has_value() ? (warning->saves_failing ? "failing saves" : "low space") : "off");
    state_.space_warning = warning;
    publish();
}

void Photobox::followSpace()
{
    if (services_.storage != nullptr)
    {
        services_.storage->setSpaceObserver([this] { onCore([this] { checkSpace(); }); });
    }
}

void Photobox::unfollowSpace()
{
    if (services_.storage != nullptr)
    {
        services_.storage->setSpaceObserver({});
    }
}

Photobox::PlaceWarnings &Photobox::warningsAt(WarningPlace place)
{
    return warnings_.at(std::to_underlying(place));
}

void Photobox::followWarnings()
{
    const auto follow = [this](WarningPlace place, WarningSource *source) {
        const auto generation = ++warningsAt(place).generation;
        if (source != nullptr)
        {
            // The set travels by value, and a hop sent before an unfollow may land after it.
            // The generation tells it apart.
            source->setWarningObserver([this, place, generation](std::vector<GuestWarning> warnings) {
                onCore([this, place, generation, warnings = std::move(warnings)]() mutable {
                    takeWarnings(place, generation, std::move(warnings));
                });
            });
        }
    };
    follow(WarningPlace::Printer, services_.printer);
    follow(WarningPlace::Storage, services_.storage);
}

void Photobox::unfollowWarnings()
{
    ++warningsAt(WarningPlace::Printer).generation;
    ++warningsAt(WarningPlace::Storage).generation;
    if (services_.printer != nullptr)
    {
        services_.printer->setWarningObserver({});
    }
    if (services_.storage != nullptr)
    {
        services_.storage->setWarningObserver({});
    }
}

void Photobox::takeWarnings(WarningPlace place, std::uint64_t generation, std::vector<GuestWarning> warnings)
{
    if (generation != warningsAt(place).generation)
    {
        return;
    }
    keepWarnings(place, std::move(warnings));
    if (mergeWarnings())
    {
        publish();
    }
}

void Photobox::keepWarnings(WarningPlace place, std::vector<GuestWarning> warnings)
{
    auto &kept = warningsAt(place);
    // An id that left is forgotten, so it counts as new when it comes back.
    std::erase_if(kept.raised, [&warnings](const auto &entry) {
        return std::ranges::none_of(warnings,
                                    [&entry](const GuestWarning &warning) { return warning.id == entry.first; });
    });
    for (const auto &warning : warnings)
    {
        if (not kept.raised.contains(warning.id))
        {
            kept.raised.emplace(warning.id, next_raise_++);
        }
    }
    kept.warnings = std::move(warnings);
}

bool Photobox::mergeWarnings()
{
    struct Raised
    {
        std::uint64_t order;
        const GuestWarning *warning;
    };
    std::vector<Raised> raised;
    const auto add = [&raised](const PlaceWarnings &from) {
        for (const auto &warning : from.warnings)
        {
            raised.push_back({.order = from.raised.at(warning.id), .warning = &warning});
        }
    };
    add(warningsAt(WarningPlace::Storage));
    // Without a session that prints, the printer does not concern guests.
    if (config_.prints)
    {
        add(warningsAt(WarningPlace::Printer));
    }
    std::ranges::sort(raised, [](const Raised &a, const Raised &b) {
        if (a.warning->importance != b.warning->importance)
        {
            return a.warning->importance > b.warning->importance;
        }
        return a.order < b.order;
    });
    auto merged = raised | std::views::transform([](const Raised &r) { return *r.warning; }) |
                  std::ranges::to<std::vector<GuestWarning>>();
    if (merged == state_.warnings)
    {
        return false;
    }
    LOG_TRACE_L1(logger_photobox(),
                 "Guests are now warned about [{}]",
                 merged | std::views::transform(&GuestWarning::id) | std::views::join_with(std::string_view{", "}) |
                     std::ranges::to<std::string>());
    state_.warnings = std::move(merged);
    return true;
}

void Photobox::unfollowDevicesOnCore()
{
    // The scope was asked to stop already, and a plain hop would be stopped with it.
    scope_.spawn(stdexec::unstoppable(stdexec::schedule(runtime_.core)) | stdexec::then([this] {
                     unfollowSpace();
                     unfollowWarnings();
                 }) |
                 logErrors());
}

void Photobox::finishShutdown() noexcept
{
    // Nothing is running any more, so every session can go.
    current_ = nullptr;
    hosts_.clear();
    shut_down_ = true;
}
} // namespace Pbox
