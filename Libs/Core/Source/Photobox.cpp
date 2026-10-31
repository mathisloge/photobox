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

void Photobox::handleStart(const std::string &session_id)
{
    if (state_.screen != GuestScreen::Idle)
    {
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
    onCoreAt(next_tick_, [this] {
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

void Photobox::capture()
{
    state_.screen = GuestScreen::Capturing;
    state_.countdown_remaining = 0;
    publish();

    std::optional<CaptureSender> request;
    try
    {
        request.emplace(camera_.capture());
    }
    catch (...)
    {
        LOG_WARNING(logger_photobox(), "The camera refused the capture: {}", describe(std::current_exception()));
        returnToIdle();
        return;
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

    scope_.spawn(
        exec::when_any(std::move(from_camera), std::move(timeout)) | stdexec::continues_on(runtime_.workers) |
        stdexec::then([size = config_.preview_size](Result<EncodedImage> photo) noexcept -> Result<PixelBuffer> {
            if (not photo.has_value())
            {
                return std::unexpected(std::move(photo.error()));
            }
            try
            {
                // Only a screen-sized preview is kept. The camera bytes are
                // dropped here until storage takes them over.
                return decodeJpegScaled(photo->bytes(), size);
            }
            catch (...)
            {
                return std::unexpected(describe(std::current_exception()));
            }
        }) |
        stdexec::continues_on(runtime_.core) | stdexec::then([this](Result<PixelBuffer> preview) {
            if (not preview.has_value())
            {
                LOG_WARNING(logger_photobox(), "The capture failed: {}", preview.error());
                returnToIdle();
                return;
            }
            showPreview(std::move(*preview));
        }) |
        stdexec::upon_error([this](std::exception_ptr error) noexcept {
            // This runs on the core, right after the step that failed there.
            LOG_ERROR(logger_photobox(), "Showing the preview failed: {}", describe(error));
            returnToIdle();
        }));
}

void Photobox::showPreview(PixelBuffer image)
{
    const auto capture_id = next_capture_id_++;
    if (preview_observer_)
    {
        preview_observer_(Preview{.capture_id = capture_id, .image = std::move(image)});
    }
    state_.screen = GuestScreen::Preview;
    state_.preview_id = capture_id;
    publish();
    onCoreAt(runtime_.core.now() + config_.preview_duration, [this] { returnToIdle(); });
}

void Photobox::returnToIdle()
{
    state_.screen = GuestScreen::Idle;
    state_.active_session.reset();
    state_.countdown_remaining = 0;
    state_.preview_id.reset();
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
