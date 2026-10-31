// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/FakeCamera.hpp"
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
    scope_.spawn(stdexec::schedule(runtime_.core) | stdexec::then([this, sink = std::move(sink)]() mutable noexcept {
                     sink_ = std::move(sink);
                     ++sink_generation_;
                 }));
}

void FakeCamera::scheduleNextFrame()
{
    // Deadlines advance by a fixed step, so the time spent drawing does not
    // stretch the interval. Frames are only drawn while someone is watching,
    // into a free pool buffer, and on the workers to keep the core responsive.
    const auto deadline = std::exchange(next_frame_, next_frame_ + options_.frame_interval);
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
    // The sink is moved out while it runs, so it may safely replace or clear
    // itself. It is put back only if it did not.
    auto active = std::exchange(sink_, {});
    const auto generation = sink_generation_;
    active(std::move(*frame));
    if (sink_generation_ == generation)
    {
        sink_ = std::move(active);
    }
}
} // namespace Pbox
