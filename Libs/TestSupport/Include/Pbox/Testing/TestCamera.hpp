// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <deque>
#include <exception>
#include <mutex>
#include <Pbox/Core/Camera.hpp>

namespace Pbox::Testing
{
/**
 * A camera the test drives by hand.
 *
 * Captures wait until the test completes or fails them, so a test decides
 * exactly when the camera answers. It expects all calls from the test's
 * thread, like the manual executor it is used with.
 */
class TestCamera final : public Camera
{
  public:
    TestCamera() = default;
    ~TestCamera() override;

    CaptureSender capture() override;
    void setLiveViewSink(LiveViewSink sink) override;

    std::size_t pendingCaptures() const;

    /// Completes the oldest pending capture.
    void completeCapture(EncodedImage image);
    void failCapture(std::exception_ptr error);

    /// Hands the frame to the sink if one is set. Otherwise the frame is dropped.
    void pushFrame(PooledFrame frame);

    struct PendingCapture
    {
        PendingCapture() = default;
        PendingCapture(const PendingCapture &) = delete;
        PendingCapture &operator=(const PendingCapture &) = delete;
        PendingCapture(PendingCapture &&) = delete;
        PendingCapture &operator=(PendingCapture &&) = delete;
        virtual ~PendingCapture() = default;
        virtual void complete(EncodedImage image) noexcept = 0;
        virtual void fail(std::exception_ptr error) noexcept = 0;
    };

    void enqueue(PendingCapture &capture);
    /// Returns false if the capture was already completed.
    bool remove(PendingCapture &capture);

  private:
    PendingCapture *takeOldest();

    mutable std::mutex mutex_;
    std::deque<PendingCapture *> pending_;
    LiveViewSink sink_;
};
} // namespace Pbox::Testing
