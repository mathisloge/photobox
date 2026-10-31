// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <exception>
#include <functional>
#include <Pbox/Imaging/FramePool.hpp>
#include <Pbox/Imaging/Image.hpp>
#include <exec/any_sender_of.hpp>
#include <stdexec/execution.hpp>
#include "CameraSettings.hpp"
#include "DeviceHealth.hpp"

namespace Pbox
{
using CaptureCompletions = stdexec::completion_signatures<stdexec::set_value_t(EncodedImage),
                                                          stdexec::set_error_t(std::exception_ptr),
                                                          stdexec::set_stopped_t()>;

/// The receiver forwards its stop token, so a capture that takes too long can be
/// cancelled through the erased sender.
using CaptureReceiver = exec::any_receiver<CaptureCompletions, StopQuery>;
using CaptureSender = exec::any_sender<CaptureReceiver>;

/// Shutting a camera down cannot fail, so the sender only completes with a value.
using ShutdownSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t()>, StopQuery>>;

using LiveViewSink = std::move_only_function<void(PooledFrame)>;

/**
 * What the core needs from any camera.
 *
 * Device libraries implement it, so the core never depends on gphoto2 or any
 * other camera library. Implementations must keep these promises, because the
 * session timeouts and shutdown rely on them:
 * - A stop request completes the capture promptly with set_stopped. A device
 *   call that is already running is left to finish inside the camera's own
 *   async scope, and its result is dropped.
 * - capture() may throw instead of returning a sender. The caller treats that
 *   like a failed capture.
 * - setLiveViewSink() is thread-safe. The old sink may still receive one more
 *   frame after it returns, so its state must stay valid until the camera is
 *   shut down.
 */
class Camera
{
  public:
    Camera() = default;
    Camera(const Camera &) = delete;
    Camera &operator=(const Camera &) = delete;
    Camera(Camera &&) = delete;
    Camera &operator=(Camera &&) = delete;
    virtual ~Camera() = default;

    /// Takes one photo. It may be called from any thread, and the sender may complete on any thread.
    virtual CaptureSender capture() = 0;

    /// Frames arrive on any thread. An empty sink stops the delivery. A sink may replace or clear itself.
    virtual void setLiveViewSink(LiveViewSink sink) = 0;

    /**
     * Reports the camera's health.
     *
     * Call it once, before using the camera. The observer hears the current
     * health right away on the caller's thread, then every change from any
     * thread. Replacing it later is not supported, so implementations need no
     * lock around it.
     */
    virtual void setHealthObserver(HealthObserver observer) = 0;

    /**
     * Stops all camera work and releases the device.
     *
     * It must complete before the camera is destroyed, because camera work
     * would otherwise outlive the camera. No other call is allowed afterwards.
     */
    virtual ShutdownSender shutdown() = 0;
};
} // namespace Pbox
