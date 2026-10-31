// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Core/Photobox.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <expected>
#include <optional>
#include <utility>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <exec/when_any.hpp>

DEFINE_LOGGER(photobox);

namespace Pbox
{
namespace
{
template <class T>
using Result = std::expected<T, std::string>;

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
} // namespace

Photobox::Photobox(Runtime runtime, Camera &camera, PhotoboxConfig config)
    : runtime_{runtime}
    , camera_{camera}
    , config_{std::move(config)}
{
    state_.sessions = config_.sessions;
    // The camera reports right away and then from its own thread. Once the box
    // shuts down, late reports start nothing.
    camera_.setHealthObserver([this](DeviceHealth health) {
        if (not stopping_)
        {
            onCore([this, health] { handleHealth(health); });
        }
    });
}

Photobox::~Photobox()
{
    if (not shut_down_)
    {
        std::fputs("Photobox destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

namespace
{
// A failing step must not take the whole box down, so errors are logged and
// the session stays where it is.
auto logErrors()
{
    return stdexec::upon_error([](std::exception_ptr error) noexcept {
        LOG_ERROR(logger_photobox(), "A session step failed: {}", describe(error));
    });
}
} // namespace

template <class Function>
void Photobox::onCore(Function function)
{
    scope_.spawn(stdexec::schedule(runtime_.core) | stdexec::then(std::move(function)) | logErrors());
}

template <class Function>
void Photobox::onCoreAt(Clock::time_point deadline, Function function)
{
    scope_.spawn(runtime_.core.schedule_at(deadline) | stdexec::then(std::move(function)) | logErrors());
}

void Photobox::startSession(std::string session_id)
{
    onCore([this, id = std::move(session_id)] { handleStart(id); });
}

void Photobox::setObserver(StateObserver observer)
{
    onCore([this, observer = std::move(observer)]() mutable {
        observer_ = std::move(observer);
        if (observer_)
        {
            observer_(state_);
        }
    });
}

void Photobox::setPreviewObserver(PreviewObserver observer)
{
    onCore([this, observer = std::move(observer)]() mutable { preview_observer_ = std::move(observer); });
}

void Photobox::configure(PhotoboxConfig config)
{
    onCore([this, config = std::move(config)]() mutable {
        if (state_.screen == GuestScreen::Idle)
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
    config_ = std::move(config);
    state_.sessions = config_.sessions;
}

void Photobox::handleStart(const std::string &session_id)
{
    if (state_.screen != GuestScreen::Idle)
    {
        return;
    }
    if (state_.camera_health != DeviceHealth::Ok)
    {
        LOG_INFO(logger_photobox(), "Ignoring a start while the camera is not ready");
        return;
    }
    const bool known =
        std::ranges::any_of(config_.sessions, [&](const SessionDescription &s) { return s.id == session_id; });
    if (not known)
    {
        LOG_WARNING(logger_photobox(), "Ignoring the unknown session '{}'", session_id);
        return;
    }
    state_.active_session = session_id;
    recovery_deadline_.reset();
    ++phase_;
    startCountdown();
}

void Photobox::startCountdown()
{
    if (config_.countdown <= std::chrono::seconds::zero())
    {
        capture();
        return;
    }
    state_.screen = GuestScreen::Countdown;
    state_.countdown_remaining = static_cast<int>(config_.countdown.count());
    next_tick_ = runtime_.core.now();
    publish();
    tick();
}

void Photobox::tick()
{
    // Ticks follow fixed deadlines, so a busy core does not stretch the countdown.
    next_tick_ += std::chrono::seconds{1};
    onCoreAt(next_tick_, [this, phase = phase_] {
        if (phase != phase_)
        {
            return;
        }
        if (state_.countdown_remaining > 1)
        {
            --state_.countdown_remaining;
            publish();
            tick();
        }
        else
        {
            capture();
        }
    });
}

void Photobox::handleHealth(DeviceHealth health)
{
    if (state_.camera_health == health)
    {
        return;
    }
    state_.camera_health = health;
    const bool in_session = state_.screen == GuestScreen::Countdown or state_.screen == GuestScreen::Capturing;
    if (health != DeviceHealth::Ok and in_session)
    {
        // The countdown pauses and a running capture is stopped. Guests wait
        // for the camera, but not forever.
        ++phase_;
        stopCaptureAttempt();
        state_.screen = GuestScreen::WaitingForCamera;
        publish();
        if (not recovery_deadline_.has_value())
        {
            recovery_deadline_ = runtime_.core.now() + config_.camera_recovery_timeout;
        }
        onCoreAt(*recovery_deadline_, [this, phase = phase_] {
            if (phase == phase_ and state_.screen == GuestScreen::WaitingForCamera)
            {
                LOG_WARNING(logger_photobox(), "The camera did not come back, the session ends");
                returnToIdle();
            }
        });
        return;
    }
    if (health == DeviceHealth::Ok and state_.screen == GuestScreen::WaitingForCamera)
    {
        // Guests have usually turned away while waiting, so the shot starts
        // over with a full countdown.
        ++phase_;
        startCountdown();
        return;
    }
    publish();
}

void Photobox::capture()
{
    state_.screen = GuestScreen::Capturing;
    state_.countdown_remaining = 0;
    publish();
    startCaptureAttempt();
}

void Photobox::startCaptureAttempt()
{
    current_attempt_ = next_attempt_id_++;
    attempt_stop_ = std::make_shared<stdexec::inplace_stop_source>();
    // Started on the core, so the coroutine resumes there after every await.
    scope_.spawn(stdexec::starts_on(runtime_.core, captureAttempt(current_attempt_, attempt_stop_)) |
                 stdexec::upon_error([this, attempt = current_attempt_](std::exception_ptr error) noexcept {
                     // The coroutine runs on the core, so this does too.
                     LOG_ERROR(logger_photobox(), "The capture attempt failed: {}", describe(error));
                     if (attempt == current_attempt_)
                     {
                         returnToIdle();
                     }
                 }));
}

void Photobox::stopCaptureAttempt()
{
    if (attempt_stop_ != nullptr)
    {
        attempt_stop_->request_stop();
        attempt_stop_.reset();
    }
    current_attempt_ = 0;
}

namespace
{
struct ForwardStop
{
    stdexec::inplace_stop_source *target;
    void operator()() const noexcept
    {
        target->request_stop();
    }
};
} // namespace

exec::task<void> Photobox::captureAttempt(std::uint64_t attempt, std::shared_ptr<stdexec::inplace_stop_source> stop)
{
    // Shutting the box down stops the attempt too.
    auto outer = co_await stdexec::read_env(stdexec::get_stop_token);
    const stdexec::stop_callback_for_t<decltype(outer), ForwardStop> forward_stop{outer, ForwardStop{stop.get()}};

    // A newer attempt or a camera loss may have come first. Then this attempt
    // must not touch the camera at all.
    if (attempt != current_attempt_)
    {
        co_return;
    }
    std::optional<CaptureSender> request;
    try
    {
        request.emplace(camera_.capture());
    }
    catch (...)
    {
        LOG_WARNING(logger_photobox(), "The camera refused the capture: {}", describe(std::current_exception()));
        returnToIdle();
        co_return;
    }
    // A camera may give up on its own, for example when it disconnects. That
    // must end the session like any other failure instead of leaving it stuck.
    auto from_camera =
        std::move(*request) |
        stdexec::then([](EncodedImage image) noexcept { return Result<EncodedImage>{std::move(image)}; }) |
        stdexec::upon_error(
            [](std::exception_ptr error) noexcept { return Result<EncodedImage>{std::unexpected(describe(error))}; }) |
        stdexec::upon_stopped([]() noexcept {
            return Result<EncodedImage>{std::unexpected(std::string{"the camera stopped the capture"})};
        });
    auto timeout = runtime_.core.schedule_after(config_.capture_timeout) | stdexec::then([]() noexcept {
                       return Result<EncodedImage>{std::unexpected(std::string{"the camera did not answer in time"})};
                   });

    // A stopped attempt ends here without running anything below.
    auto photo = co_await stdexec::write_env(exec::when_any(std::move(from_camera), std::move(timeout)),
                                             stdexec::prop{stdexec::get_stop_token, stop->get_token()});
    if (attempt != current_attempt_)
    {
        co_return;
    }
    if (not photo.has_value())
    {
        LOG_WARNING(logger_photobox(), "The capture failed: {}", photo.error());
        returnToIdle();
        co_return;
    }

    // Only a screen-sized preview is kept. The camera bytes are dropped with
    // the photo until storage takes them over.
    auto preview = co_await (stdexec::schedule(runtime_.workers) |
                             stdexec::then([&photo, size = config_.preview_size]() noexcept -> Result<PixelBuffer> {
                                 try
                                 {
                                     return decodeJpegScaled(photo->bytes(), size);
                                 }
                                 catch (...)
                                 {
                                     return std::unexpected(describe(std::current_exception()));
                                 }
                             }));
    if (attempt != current_attempt_)
    {
        co_return;
    }
    if (not preview.has_value())
    {
        LOG_WARNING(logger_photobox(), "The capture failed: {}", preview.error());
        returnToIdle();
        co_return;
    }
    showPreview(std::move(*preview));
}

void Photobox::showPreview(PixelBuffer image)
{
    const auto capture_id = next_capture_id_++;
    if (preview_observer_)
    {
        preview_observer_(Preview{.capture_id = capture_id, .image = std::move(image)});
    }
    recovery_deadline_.reset();
    state_.screen = GuestScreen::Preview;
    state_.preview_id = capture_id;
    publish();
    onCoreAt(runtime_.core.now() + config_.preview_duration, [this, phase = phase_] {
        if (phase == phase_)
        {
            returnToIdle();
        }
    });
}

void Photobox::returnToIdle()
{
    ++phase_;
    stopCaptureAttempt();
    recovery_deadline_.reset();
    state_.screen = GuestScreen::Idle;
    state_.active_session.reset();
    state_.countdown_remaining = 0;
    state_.preview_id.reset();
    if (pending_config_.has_value())
    {
        applyConfig(*std::exchange(pending_config_, std::nullopt));
    }
    publish();
}

void Photobox::publish()
{
    ++state_.revision;
    if (observer_)
    {
        observer_(state_);
    }
}
} // namespace Pbox
