// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <Pbox/Core/Camera.hpp>
#include <Pbox/Core/CameraSettings.hpp>
#include <Pbox/Core/Runtime.hpp>
#include <Pbox/Imaging/FramePool.hpp>
#include <exec/async_scope.hpp>
#include <exec/task.hpp>
#include "Device.hpp"

namespace Pbox
{
struct GPhoto2CameraOptions
{
    Size live_view_target{1280, 720};
    /// Big enough for common Canon and Nikon previews, small enough for a Raspberry Pi.
    Size live_view_max{1280, 960};
    std::size_t live_view_buffers{3};
    std::chrono::milliseconds live_view_interval{40};
    std::chrono::milliseconds reconnect_interval{1000};
    std::chrono::milliseconds busy_retry_interval{250};
    std::chrono::milliseconds busy_retry_limit{3000};
    int preview_failures_before_reconnect{5};
};

namespace Detail
{
/// One requested photo. Whoever claims it first completes it, so a stop and a late photo never collide.
struct CaptureRequest
{
    CaptureRequest() = default;
    CaptureRequest(const CaptureRequest &) = delete;
    CaptureRequest &operator=(const CaptureRequest &) = delete;
    CaptureRequest(CaptureRequest &&) = delete;
    CaptureRequest &operator=(CaptureRequest &&) = delete;
    virtual ~CaptureRequest() = default;

    bool tryClaim() noexcept
    {
        return not claimed.exchange(true);
    }
    bool isClaimed() const noexcept
    {
        return claimed.load();
    }

    // Only called by whoever won tryClaim().
    virtual void deliver(EncodedImage photo) noexcept = 0;
    virtual void fail(std::exception_ptr error) noexcept = 0;
    virtual void stop() noexcept = 0;

  private:
    std::atomic_bool claimed{false};
};
} // namespace Detail

/**
 * A real camera through libgphoto2.
 *
 * Every device call runs on camera_thread, which must have exactly one thread,
 * because libgphoto2 is not safe to use from several threads for one camera.
 * The camera reconnects on its own and reports its health while doing so.
 */
class GPhoto2Camera final : public Camera, public CameraSettings
{
  public:
    GPhoto2Camera(ExecutorScheduler camera_thread,
                  Runtime runtime,
                  std::unique_ptr<GPhoto2::DeviceFactory> factory,
                  GPhoto2CameraOptions options = {});
    GPhoto2Camera(const GPhoto2Camera &) = delete;
    GPhoto2Camera &operator=(const GPhoto2Camera &) = delete;
    GPhoto2Camera(GPhoto2Camera &&) = delete;
    GPhoto2Camera &operator=(GPhoto2Camera &&) = delete;
    /// Terminates unless shutdown() has completed, because camera work would outlive the camera.
    ~GPhoto2Camera() override;

    CaptureSender capture() override;
    void setLiveViewSink(LiveViewSink sink) override;
    void setHealthObserver(HealthObserver observer) override;

    SettingsSender readSettings() override;
    DoneSender applySetting(std::string id, std::string value) override;
    DoneSender focusNow() override;
    void setDesiredSettings(std::map<std::string, std::string> settings) override;

    /**
     * Stops the camera loop and closes the device.
     *
     * Waiting captures complete stopped. A device call that is running when
     * this is called finishes first. No other call is allowed afterwards.
     */
    auto shutdown()
    {
        stopping_ = true;
        scope_.request_stop();
        return scope_.on_empty() | stdexec::then([this]() noexcept { finishShutdown(); });
    }

    /// Used by capture operations to hand their request to the camera thread.
    void enqueue(std::shared_ptr<Detail::CaptureRequest> request);
    /// Completes a stopped request on the core, never inside a stop callback.
    void completeStopped(std::shared_ptr<Detail::CaptureRequest> request);

  private:
    exec::task<void> run();
    exec::task<void> connect();
    exec::task<void> captureOldest();
    exec::task<void> previewOnce();
    void dropDevice();
    GPhoto2::Device &connectedDevice();
    void applySettingTo(GPhoto2::Device &device, std::string_view id, std::string_view value);
    void applyDesiredSettings();
    void setHealth(DeviceHealth health);
    void finishShutdown() noexcept;

    ExecutorScheduler camera_thread_;
    Runtime runtime_;
    std::unique_ptr<GPhoto2::DeviceFactory> factory_;
    GPhoto2CameraOptions options_;
    FramePool pool_;

    // Only touched on the camera thread.
    std::unique_ptr<GPhoto2::Device> device_;
    // A stopped capture completes on the core while the camera thread may still be
    // inside a device call and hold the request. Shared ownership keeps the request
    // alive until both sides have let go, without making the stop wait for the camera.
    std::deque<std::shared_ptr<Detail::CaptureRequest>> queue_;
    std::optional<Clock::time_point> busy_since_;
    int preview_failures_{0};
    LiveViewSink sink_;
    std::map<std::string, std::string> desired_settings_;

    // The observer is set from another thread while the loop may already report.
    std::mutex health_mutex_;
    DeviceHealth health_{DeviceHealth::Connecting};
    HealthObserver health_observer_;

    std::atomic_bool stopping_{false};
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
