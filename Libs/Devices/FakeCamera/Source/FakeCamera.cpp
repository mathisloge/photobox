// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/FakeCamera.hpp"
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>

namespace Pbox
{
FakeCamera::FakeCamera(Runtime runtime, FakeCameraOptions options)
    : runtime_{runtime}
    , options_{options}
    , pool_{options.live_view_size, options.live_view_buffers}
{
    scheduleNextFrame();
}

FakeCamera::~FakeCamera()
{
    // Owners should await shutdown() first. This only catches the case where
    // they did not, and it needs a running executor to finish.
    stdexec::sync_wait(shutdown());
}

CaptureSender FakeCamera::capture()
{
    const auto seed = ++capture_counter_;
    return stdexec::schedule(runtime_.workers) | stdexec::then([size = options_.capture_size, seed] {
               return encodeJpeg(makeTestPattern(size, seed).view());
           });
}

void FakeCamera::setLiveViewSink(LiveViewSink sink)
{
    const std::scoped_lock lock{sink_mutex_};
    sink_ = std::move(sink);
}

void FakeCamera::scheduleNextFrame()
{
    // Frames are only drawn while someone is watching, and only into a free
    // pool buffer. Drawing happens on the workers to keep the core responsive.
    scope_.spawn(runtime_.core.schedule_after(options_.frame_interval) | stdexec::then([this]() noexcept {
                     const std::scoped_lock lock{sink_mutex_};
                     return sink_ ? pool_.acquire(options_.live_view_size) : std::nullopt;
                 }) |
                 stdexec::continues_on(runtime_.workers) |
                 stdexec::then([seed = frame_counter_++](std::optional<PooledFrame> frame) noexcept {
                     if (frame.has_value())
                     {
                         drawTestPattern(frame->rgba(), frame->size(), seed);
                     }
                     return frame;
                 }) |
                 stdexec::continues_on(runtime_.core) |
                 stdexec::then([this](std::optional<PooledFrame> frame) noexcept {
                     deliver(std::move(frame));
                     scheduleNextFrame();
                 }));
}

void FakeCamera::deliver(std::optional<PooledFrame> frame)
{
    if (not frame.has_value())
    {
        return;
    }
    const std::scoped_lock lock{sink_mutex_};
    if (sink_)
    {
        sink_(std::move(*frame));
    }
}
} // namespace Pbox
