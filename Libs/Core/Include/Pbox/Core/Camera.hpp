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

namespace Pbox
{
using CaptureCompletions = stdexec::completion_signatures<stdexec::set_value_t(EncodedImage),
                                                          stdexec::set_error_t(std::exception_ptr),
                                                          stdexec::set_stopped_t()>;

/// The receiver forwards its stop token, so a capture that takes too long can be
/// cancelled through the erased sender.
using CaptureReceiver =
    exec::any_receiver<CaptureCompletions,
                       exec::queries<stdexec::inplace_stop_token(stdexec::get_stop_token_t) noexcept>>;
using CaptureSender = exec::any_sender<CaptureReceiver>;

using LiveViewSink = std::move_only_function<void(PooledFrame)>;

/**
 * What the core needs from any camera.
 *
 * Device libraries implement it, so the core never depends on gphoto2 or any
 * other camera library.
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
};
} // namespace Pbox
