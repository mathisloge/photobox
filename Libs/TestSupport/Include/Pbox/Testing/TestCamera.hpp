// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <Pbox/Core/Camera.hpp>

namespace Pbox::Testing
{
namespace Detail
{
template <class Receiver>
struct TestCaptureOperation;
template <class Device, class Pending, class Receiver>
struct PendingOperation;
} // namespace Detail

/**
 * A camera the test drives by hand.
 *
 * Captures wait until the test completes or fails them, so a test decides
 * exactly when the camera answers. It is not thread-safe. Every call,
 * including stop requests, must come from the test's thread, like the manual
 * executor it is used with.
 */
class TestCamera final : public Camera
{
  public:
    TestCamera() = default;
    /// Terminates if a capture is still pending, because it would be left dangling.
    ~TestCamera() override;

    CaptureSender capture() override;
    void setLiveViewSink(LiveViewSink sink) override;
    void setHealthObserver(HealthObserver observer) override;
    /// Nothing runs in the background, so there is nothing to wait for.
    ShutdownSender shutdown() override;

    /// Starts as Ok. The observer only hears about real changes.
    void setHealth(DeviceHealth health);
    DeviceHealth health() const;

    std::size_t pendingCaptures() const;

    /// Completes the oldest pending capture.
    void completeCapture(CameraPhoto photo);
    /// A photo without a RAW.
    void completeCapture(EncodedImage image);
    void failCapture(std::exception_ptr error);
    /// The camera gives up on the oldest capture by itself, as a disconnecting camera would.
    void abandonCapture();
    /// The next call to capture() throws instead of returning a sender.
    void refuseNextCapture();

    /// Hands the frame to the sink if one is set. The sink may replace or clear itself.
    void pushFrame(PooledFrame frame);

  private:
    template <class Receiver>
    friend struct Detail::TestCaptureOperation;
    template <class Device, class Pending, class Receiver>
    friend struct Detail::PendingOperation;

    /// The part of a capture operation the camera needs to finish it.
    struct PendingCapture
    {
        PendingCapture() = default;
        PendingCapture(const PendingCapture &) = delete;
        PendingCapture &operator=(const PendingCapture &) = delete;
        PendingCapture(PendingCapture &&) = delete;
        PendingCapture &operator=(PendingCapture &&) = delete;
        virtual ~PendingCapture() = default;
        virtual void complete(CameraPhoto photo) noexcept = 0;
        virtual void fail(std::exception_ptr error) noexcept = 0;
        virtual void abandon() noexcept = 0;
    };

    void enqueue(PendingCapture &capture);
    /// Returns false if the capture was already completed.
    bool remove(PendingCapture &capture);
    PendingCapture &takeOldest();

    std::deque<PendingCapture *> pending_;
    LiveViewSink sink_;
    std::uint64_t sink_generation_{0};
    bool refuse_next_capture_{false};
    DeviceHealth health_{DeviceHealth::Ok};
    HealthObserver health_observer_;
};
} // namespace Pbox::Testing
