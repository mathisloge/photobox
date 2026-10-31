// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/FakeCamera.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <utility>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>

namespace Pbox
{
FakeCamera::FakeCamera(Runtime runtime, FakeCameraOptions options)
    : runtime_{runtime}
    , options_{options}
    , pool_{options.live_view_size, options.live_view_buffers}
    , next_frame_{runtime.core.now() + options.frame_interval}
{
    scheduleNextFrame();
}

FakeCamera::~FakeCamera()
{
    if (not shut_down_)
    {
        std::fputs("FakeCamera destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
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
    scope_.spawn(stdexec::schedule(runtime_.core) |
                 stdexec::then([this, sink = std::move(sink)]() mutable noexcept { sink_ = std::move(sink); }));
}

void FakeCamera::scheduleNextFrame()
{
    // Deadlines advance by a fixed step, so the time spent drawing does not
    // stretch the interval. A core that fell behind skips the missed slots
    // instead of sending a burst of stale frames. Frames are only drawn while
    // someone is watching, into a free pool buffer, and on the workers to keep
    // the core responsive.
    const auto deadline = std::max(next_frame_, runtime_.core.now());
    next_frame_ = deadline + options_.frame_interval;
    scope_.spawn(
        runtime_.core.schedule_at(deadline) |
        stdexec::then([this]() noexcept { return sink_ ? pool_.acquire(options_.live_view_size) : std::nullopt; }) |
        stdexec::continues_on(runtime_.workers) |
        stdexec::then([seed = frame_counter_++](std::optional<PooledFrame> frame) noexcept {
            if (frame.has_value())
            {
                drawTestPattern(frame->rgba(), frame->size(), seed);
            }
            return frame;
        }) |
        stdexec::continues_on(runtime_.core) | stdexec::then([this](std::optional<PooledFrame> frame) noexcept {
            deliver(std::move(frame));
            scheduleNextFrame();
        }));
}

void FakeCamera::deliver(std::optional<PooledFrame> frame)
{
    if (not frame.has_value() or not sink_)
    {
        return;
    }
    // A sink that replaces or clears itself does so through setLiveViewSink,
    // which runs as a later core step, so calling it directly is safe.
    sink_(std::move(*frame));
}
} // namespace Pbox
