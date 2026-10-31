// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <Pbox/Core/Camera.hpp>
#include <Pbox/Core/Runtime.hpp>
#include <Pbox/Imaging/FramePool.hpp>
#include <exec/async_scope.hpp>

namespace Pbox
{
struct FakeCameraOptions
{
    Size live_view_size{1280, 720};
    std::chrono::milliseconds frame_interval{33};
    Size capture_size{3000, 2000};
    /// How many frames may be in flight. When none is free, a frame is skipped.
    std::size_t live_view_buffers{3};
};

/// Stands in for a real camera in developer mode and tests. Live view is a moving test pattern.
class FakeCamera final : public Camera
{
  public:
    explicit FakeCamera(Runtime runtime, FakeCameraOptions options = {});
    ~FakeCamera() override;

    CaptureSender capture() override;
    void setLiveViewSink(LiveViewSink sink) override;

    /// Stops the frame loop. Completes once no frame work is left.
    auto shutdown()
    {
        scope_.request_stop();
        return scope_.on_empty();
    }

  private:
    void scheduleNextFrame();
    void deliver(std::optional<PooledFrame> frame);

    Runtime runtime_;
    FakeCameraOptions options_;
    FramePool pool_;
    std::mutex sink_mutex_;
    LiveViewSink sink_;
    std::uint32_t frame_counter_{0};
    std::uint32_t capture_counter_{0};
    exec::async_scope scope_;
};
} // namespace Pbox
