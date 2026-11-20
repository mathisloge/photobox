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
#include <stdexec/execution.hpp>
#include "Device.hpp"

namespace Pbox
{
/// Tuning for GPhoto2Camera. The defaults suit a Canon EOS on a Raspberry Pi.
struct GPhoto2CameraOptions
{
    /// The size the live view is shown at. Previews are decoded to the smallest size that covers it.
    Size live_view_target{1280, 720};
    /// Big enough for common Canon and Nikon previews, small enough for a Raspberry Pi.
    Size live_view_max{1280, 960};
    /// How many decoded frames can be on their way to the screen at once.
    std::size_t live_view_buffers{3};
    /// The pause between two previews, which leaves the camera time for other calls.
    std::chrono::milliseconds live_view_interval{40};
    /// How often a missing or broken camera is looked for again.
    std::chrono::milliseconds reconnect_interval{1000};
    /// How long to wait before asking a busy camera again for the photo.
    std::chrono::milliseconds busy_retry_interval{250};
    /// How long a camera may stay busy before the photo fails.
    std::chrono::milliseconds busy_retry_limit{3000};
    /// Previews in a row that fail because the connection is gone, after which the camera reconnects.
    int preview_failures_before_reconnect{5};
};

namespace Detail
{
template <class Receiver>
struct CaptureOperation;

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

    /// Completes the capture with its photo. Only whoever won tryClaim() calls it.
    virtual void deliver(CameraPhoto photo) noexcept = 0;
    /// Completes the capture with an error. Only whoever won tryClaim() calls it.
    virtual void fail(std::exception_ptr error) noexcept = 0;
    /// Completes the capture as stopped. Only whoever won tryClaim() calls it.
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
    void setKeepPhotosOnCamera(bool keep) override;
    PhotoKeeping photoKeeping() const override;

    /**
     * Stops the camera loop and closes the device.
     *
     * Waiting captures complete stopped. A device call that is running when
     * this is called finishes first. The core and the camera thread must keep
     * running until this completes, because stopped captures finish on the core
     * and the device is closed on the camera thread. Stop the captures you still
     * wait for before calling this. No other call is allowed afterwards.
     */
    ShutdownSender shutdown() override;

  private:
    template <class Receiver>
    friend struct Detail::CaptureOperation;

    /// Hands a capture to the camera thread.
    void enqueue(std::shared_ptr<Detail::CaptureRequest> request);
    /// Completes a stopped capture on the core, never inside its stop callback.
    void completeStopped(std::shared_ptr<Detail::CaptureRequest> request);

    stdexec::task<void> run();
    stdexec::task<void> connect();
    stdexec::task<void> captureOldest();
    stdexec::task<void> previewOnce();
    /// Decodes a live view frame into a pooled buffer, on the workers. Empty when every buffer is in use.
    std::optional<PooledFrame> decodePreview(const EncodedImage &preview);
    /// Forgets the device and reports Connecting, so the loop looks for the camera again.
    void dropDevice();
    /// The open device, or GPhoto2::Error when no camera is connected.
    GPhoto2::Device &connectedDevice();
    /// Writes one curated setting under the first name the camera knows.
    void applySettingTo(GPhoto2::Device &device, std::string_view id, std::string_view value);
    /// Applies the event's settings to a freshly opened camera and only logs what it rejects.
    void applyDesiredSettings();
    /**
     * Tells the device whether to keep photos and, when asked to, points the camera at its card.
     *
     * A camera that cannot do it is told to delete its photos, and a warning is logged once.
     */
    void applyPhotoKeeping();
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
    std::string last_connect_error_;
    LiveViewSink sink_;
    std::map<std::string, std::string> desired_settings_;
    // The wish is set on the camera thread, the answer is read from any thread.
    bool keep_photos_wish_{false};
    std::atomic<PhotoKeeping> photo_keeping_{PhotoKeeping::Off};

    // The observer is set from another thread while the loop may already report.
    std::mutex health_mutex_;
    DeviceHealth health_{DeviceHealth::Connecting};
    HealthObserver health_observer_;

    std::atomic_bool stopping_{false};
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
