// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Core/Camera.hpp>
#include <Pbox/Core/CameraSettings.hpp>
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

/**
 * Stands in for a real camera in developer mode and tests.
 *
 * Live view is a moving test pattern. The sink is only ever called on the
 * core executor, so it may replace or clear itself. It is always healthy and
 * keeps a Canon-like set of settings in memory, so the admin pages work
 * without a camera. Settings senders must finish before shutdown().
 */
class FakeCamera final : public Camera, public CameraSettings
{
  public:
    explicit FakeCamera(Runtime runtime, FakeCameraOptions options = {});
    /// Terminates unless shutdown() has completed, because frame work would outlive the camera.
    ~FakeCamera() override;

    CaptureSender capture() override;
    /// Takes effect on the core executor, so one more frame may still reach the old sink.
    void setLiveViewSink(LiveViewSink sink) override;
    /// The fake camera is always ready, so the observer hears Ok once.
    void setHealthObserver(HealthObserver observer) override;

    SettingsSender readSettings() override;
    DoneSender applySetting(std::string id, std::string value) override;
    DoneSender focusNow() override;
    void setDesiredSettings(std::map<std::string, std::string> settings) override;
    void setKeepPhotosOnCamera(bool keep) override;
    /// OnCard while asked to keep and Off otherwise, so the developer-mode camera page never shows the note.
    PhotoKeeping photoKeeping() const override;

    /// Stops the frame loop. Completes once no frame work is left. No other call is allowed afterwards.
    ShutdownSender shutdown() override;

  private:
    void scheduleNextFrame();
    void drawAndDeliver(PooledFrame frame);
    void deliver(PooledFrame frame);

    Runtime runtime_;
    FakeCameraOptions options_;
    FramePool pool_;
    LiveViewSink sink_;
    // Only touched on the core executor.
    std::vector<CameraSetting> settings_;
    Clock::time_point next_frame_;
    std::uint32_t frame_counter_{0};
    std::atomic_uint32_t capture_counter_{0};
    std::atomic_bool keep_photos_{false};
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
