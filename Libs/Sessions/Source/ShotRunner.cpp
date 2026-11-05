// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Sessions/ShotRunner.hpp"
#include <algorithm>
#include <expected>
#include <format>
#include <utility>
#include <Pbox/Collage/Render.hpp>
#include <Pbox/Core/Describe.hpp>
#include <Pbox/Core/Offload.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <exec/when_any.hpp>

namespace Pbox
{
namespace
{
template <class T>
using Result = std::expected<T, std::string>;

struct DecodedShot
{
    PixelBuffer preview;
    std::optional<EncodedImage> slot_photo;
};

struct ForwardStop
{
    stdexec::inplace_stop_source *target;
    void operator()() const noexcept
    {
        target->request_stop();
    }
};

std::chrono::milliseconds until(Clock::time_point deadline, Clock::time_point now)
{
    return std::max(std::chrono::ceil<std::chrono::milliseconds>(deadline - now), std::chrono::milliseconds::zero());
}

// The preview and, for a collage, the slot's photo. The original is never decoded at full size.
DecodedShot decodeShot(const EncodedImage &original, std::optional<Size> slot, Size preview_size)
{
    DecodedShot shot{.preview = decodeJpegScaled(original.bytes(), preview_size), .slot_photo = std::nullopt};
    if (slot.has_value())
    {
        shot.slot_photo = prepareSlotPhoto(original.bytes(), *slot);
    }
    return shot;
}

// The camera's photo, or why there is none. A camera may give up on its own, for example when it disconnects, and
// that must count as a failed photo instead of leaving the session stuck.
auto photoOrReason(CaptureSender request, ExecutorScheduler core, Clock::duration timeout)
{
    auto from_camera =
        std::move(request) |
        stdexec::then([](EncodedImage image) noexcept { return Result<EncodedImage>{std::move(image)}; }) |
        stdexec::upon_error(
            [](std::exception_ptr error) noexcept { return Result<EncodedImage>{std::unexpected(describe(error))}; }) |
        stdexec::upon_stopped([]() noexcept {
            return Result<EncodedImage>{std::unexpected(std::string{"the camera stopped the capture"})};
        });
    auto too_late = core.schedule_after(timeout) | stdexec::then([]() noexcept {
                        return Result<EncodedImage>{std::unexpected(std::string{"the camera did not answer in time"})};
                    });
    return exec::when_any(std::move(from_camera), std::move(too_late));
}
} // namespace

ShotRunner::ShotRunner(SessionContext &context, SessionView &view, ShotEvents events)
    : context_{context}
    , view_{view}
    , events_{std::move(events)}
{}

void ShotRunner::start(std::optional<Size> slot)
{
    slot_ = slot;
    active_ = true;
    recovery_deadline_.reset();
    ++phase_;
    // The camera may have gone away between two shots. Then the shot waits for it like any other.
    if (not context_.cameraReady())
    {
        waitForCamera();
        return;
    }
    startCountdown();
}

void ShotRunner::startCountdown()
{
    view_.preview_id.reset();
    if (context_.timings().countdown <= std::chrono::seconds::zero())
    {
        capture();
        return;
    }
    view_.screen = GuestScreen::Countdown;
    view_.countdown_remaining = static_cast<int>(context_.timings().countdown.count());
    next_tick_ = context_.runtime().core.now();
    context_.publish(view_);
    tick();
}

void ShotRunner::tick()
{
    // Ticks follow fixed deadlines, so a busy core does not stretch the countdown.
    next_tick_ += std::chrono::seconds{1};
    context_.after(until(next_tick_, context_.runtime().core.now()), [this, phase = phase_] {
        if (phase != phase_)
        {
            return;
        }
        if (view_.countdown_remaining > 1)
        {
            --view_.countdown_remaining;
            context_.publish(view_);
            tick();
        }
        else
        {
            capture();
        }
    });
}

void ShotRunner::capture()
{
    view_.screen = GuestScreen::Capturing;
    view_.countdown_remaining = 0;
    context_.publish(view_);
    startAttempt();
}

void ShotRunner::startAttempt()
{
    current_attempt_ = next_attempt_id_++;
    attempt_stop_ = std::make_shared<stdexec::inplace_stop_source>();
    context_.run(attempt(current_attempt_, attempt_stop_));
}

void ShotRunner::stopAttempt()
{
    if (attempt_stop_ != nullptr)
    {
        attempt_stop_->request_stop();
        attempt_stop_.reset();
    }
    current_attempt_ = 0;
}

void ShotRunner::end()
{
    ++phase_;
    active_ = false;
    decoding_ = false;
    recovery_deadline_.reset();
    stopAttempt();
}

void ShotRunner::cameraLost()
{
    // Once the photo has arrived, the camera is no longer needed for this shot.
    const bool needs_camera =
        view_.screen == GuestScreen::Countdown or (view_.screen == GuestScreen::Capturing and not decoding_);
    if (not active_ or not needs_camera)
    {
        return;
    }
    // The countdown pauses and a running capture is stopped. Guests wait for
    // the camera, but not forever.
    ++phase_;
    stopAttempt();
    waitForCamera();
}

void ShotRunner::waitForCamera()
{
    // The last photo is no longer what guests are looking at.
    view_.preview_id.reset();
    view_.screen = GuestScreen::WaitingForCamera;
    context_.publish(view_);
    const auto now = context_.runtime().core.now();
    if (not recovery_deadline_.has_value())
    {
        recovery_deadline_ = now + context_.timings().camera_recovery_timeout;
    }
    context_.after(until(*recovery_deadline_, now), [this, phase = phase_] {
        if (phase == phase_ and view_.screen == GuestScreen::WaitingForCamera)
        {
            end();
            events_.gave_up();
        }
    });
}

void ShotRunner::cameraBack()
{
    if (not active_ or view_.screen != GuestScreen::WaitingForCamera)
    {
        return;
    }
    ++phase_;
    startCountdown();
}

exec::task<void> ShotRunner::attempt(std::uint64_t attempt, std::shared_ptr<stdexec::inplace_stop_source> stop)
{
    // Ending the session stops the attempt too.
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
        request.emplace(context_.camera().capture());
    }
    catch (...)
    {
        end();
        events_.failed(std::format("the camera refused the capture: {}", describe(std::current_exception())));
        co_return;
    }
    // A stopped attempt ends here without running anything below.
    auto photo = co_await stdexec::write_env(
        photoOrReason(std::move(*request), context_.runtime().core, context_.timings().capture_timeout),
        stdexec::prop{stdexec::get_stop_token, stop->get_token()});
    if (attempt != current_attempt_)
    {
        co_return;
    }
    if (not photo.has_value())
    {
        end();
        events_.failed(photo.error());
        co_return;
    }

    decoding_ = true;
    // The original is only read on the workers. It is never decoded at full size.
    EncodedImage original{std::move(*photo)};
    auto decoded =
        co_await offload(context_.runtime().workers, [&original, slot = slot_, size = context_.timings().preview_size] {
            return decodeShot(original, slot, size);
        });
    if (attempt != current_attempt_)
    {
        co_return;
    }
    end();
    if (not decoded.has_value())
    {
        events_.failed(decoded.error());
        co_return;
    }
    events_.taken({.preview = std::move(decoded->preview),
                   .slot_photo = std::move(decoded->slot_photo),
                   .original = std::move(original)});
}
} // namespace Pbox
