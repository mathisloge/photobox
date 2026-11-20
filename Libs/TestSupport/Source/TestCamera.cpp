// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TestCamera.hpp"
#include <algorithm>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <utility>
#include "PendingOperation.hpp"

namespace Pbox::Testing
{
namespace Detail
{
template <class Receiver>
struct TestCaptureOperation final : PendingOperation<TestCamera, TestCamera::PendingCapture, Receiver>
{
    using PendingOperation<TestCamera, TestCamera::PendingCapture, Receiver>::PendingOperation;

    void complete(CameraPhoto photo) noexcept override
    {
        this->finish(stdexec::set_value, std::move(photo));
    }

    void fail(std::exception_ptr error) noexcept override
    {
        this->finish(stdexec::set_error, std::move(error));
    }

    void abandon() noexcept override
    {
        this->finish(stdexec::set_stopped);
    }
};
} // namespace Detail

namespace
{
struct TestCaptureSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = CaptureCompletions;

    TestCamera *camera;

    template <stdexec::receiver Receiver>
    Detail::TestCaptureOperation<Receiver> connect(Receiver receiver) const
    {
        return Detail::TestCaptureOperation<Receiver>{*camera, std::move(receiver)};
    }
};
} // namespace

TestCamera::~TestCamera()
{
    if (not pending_.empty())
    {
        std::fputs("TestCamera destroyed with pending captures. Complete or stop them first.\n", stderr);
        std::terminate();
    }
}

CaptureSender TestCamera::capture()
{
    if (std::exchange(refuse_next_capture_, false))
    {
        throw std::runtime_error{"TestCamera refused the capture"};
    }
    return TestCaptureSender{this};
}

void TestCamera::setHealthObserver(HealthObserver observer)
{
    health_observer_ = std::move(observer);
    if (health_observer_)
    {
        health_observer_(health_);
    }
}

void TestCamera::setHealth(DeviceHealth health)
{
    if (std::exchange(health_, health) != health and health_observer_)
    {
        health_observer_(health_);
    }
}

DeviceHealth TestCamera::health() const
{
    return health_;
}

void TestCamera::setLiveViewSink(LiveViewSink sink)
{
    sink_ = std::move(sink);
    ++sink_generation_;
}

std::size_t TestCamera::pendingCaptures() const
{
    return pending_.size();
}

void TestCamera::completeCapture(CameraPhoto photo)
{
    takeOldest().complete(std::move(photo));
}

void TestCamera::completeCapture(EncodedImage image)
{
    completeCapture(CameraPhoto{.jpeg = std::move(image)});
}

void TestCamera::failCapture(std::exception_ptr error)
{
    takeOldest().fail(std::move(error));
}

void TestCamera::abandonCapture()
{
    takeOldest().abandon();
}

void TestCamera::refuseNextCapture()
{
    refuse_next_capture_ = true;
}

void TestCamera::pushFrame(PooledFrame frame)
{
    if (not sink_)
    {
        return;
    }
    // The sink is moved out while it runs, so it may safely replace or clear
    // itself. It is put back only if it did not.
    auto active = std::exchange(sink_, {});
    const auto generation = sink_generation_;
    active(std::move(frame));
    if (sink_generation_ == generation)
    {
        sink_ = std::move(active);
    }
}

void TestCamera::enqueue(PendingCapture &capture)
{
    pending_.push_back(&capture);
}

bool TestCamera::remove(PendingCapture &capture)
{
    const auto it = std::ranges::find(pending_, &capture);
    if (it == pending_.end())
    {
        return false;
    }
    pending_.erase(it);
    return true;
}

TestCamera::PendingCapture &TestCamera::takeOldest()
{
    if (pending_.empty())
    {
        throw std::logic_error{"TestCamera: there is no pending capture"};
    }
    auto *capture = pending_.front();
    pending_.pop_front();
    return *capture;
}

ShutdownSender TestCamera::shutdown()
{
    return stdexec::just();
}
} // namespace Pbox::Testing
