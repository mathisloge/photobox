// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TestCamera.hpp"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>

namespace Pbox::Testing
{
namespace
{
template <class Receiver>
struct CaptureOperation final : TestCamera::PendingCapture
{
    using operation_state_concept = stdexec::operation_state_t;
    using StopToken = stdexec::stop_token_of_t<stdexec::env_of_t<Receiver>>;

    struct OnStop
    {
        CaptureOperation *self;
        void operator()() const noexcept
        {
            self->requestStop();
        }
    };

    CaptureOperation(TestCamera &camera, Receiver receiver)
        : camera{&camera}
        , receiver{std::move(receiver)}
    {}

    TestCamera *camera;
    Receiver receiver;
    std::optional<stdexec::stop_callback_for_t<StopToken, OnStop>> on_stop;
    bool starting{false};
    bool stop_during_start{false};

    void start() & noexcept
    {
        auto token = stdexec::get_stop_token(stdexec::get_env(receiver));
        if (token.stop_requested())
        {
            stdexec::set_stopped(std::move(receiver));
            return;
        }
        camera->enqueue(*this);
        // A stop that arrives while the callback is being registered must not
        // complete the operation inside emplace, so it is finished afterwards.
        starting = true;
        on_stop.emplace(std::move(token), OnStop{this});
        starting = false;
        if (stop_during_start)
        {
            on_stop.reset();
            stdexec::set_stopped(std::move(receiver));
        }
    }

    void requestStop() noexcept
    {
        if (not camera->remove(*this))
        {
            return;
        }
        if (starting)
        {
            stop_during_start = true;
            return;
        }
        stdexec::set_stopped(std::move(receiver));
    }

    void complete(EncodedImage image) noexcept override
    {
        on_stop.reset();
        stdexec::set_value(std::move(receiver), std::move(image));
    }

    void fail(std::exception_ptr error) noexcept override
    {
        on_stop.reset();
        stdexec::set_error(std::move(receiver), std::move(error));
    }
};

struct TestCaptureSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = CaptureCompletions;

    TestCamera *camera;

    template <stdexec::receiver Receiver>
    CaptureOperation<Receiver> connect(Receiver receiver) const
    {
        return CaptureOperation<Receiver>{*camera, std::move(receiver)};
    }
};
} // namespace

TestCamera::~TestCamera() = default;

CaptureSender TestCamera::capture()
{
    return TestCaptureSender{this};
}

void TestCamera::setLiveViewSink(LiveViewSink sink)
{
    const std::scoped_lock lock{mutex_};
    sink_ = std::move(sink);
}

std::size_t TestCamera::pendingCaptures() const
{
    const std::scoped_lock lock{mutex_};
    return pending_.size();
}

void TestCamera::completeCapture(EncodedImage image)
{
    takeOldest()->complete(std::move(image));
}

void TestCamera::failCapture(std::exception_ptr error)
{
    takeOldest()->fail(std::move(error));
}

void TestCamera::pushFrame(PooledFrame frame)
{
    const std::scoped_lock lock{mutex_};
    if (sink_)
    {
        sink_(std::move(frame));
    }
}

void TestCamera::enqueue(PendingCapture &capture)
{
    const std::scoped_lock lock{mutex_};
    pending_.push_back(&capture);
}

bool TestCamera::remove(PendingCapture &capture)
{
    const std::scoped_lock lock{mutex_};
    const auto it = std::ranges::find(pending_, &capture);
    if (it == pending_.end())
    {
        return false;
    }
    pending_.erase(it);
    return true;
}

TestCamera::PendingCapture *TestCamera::takeOldest()
{
    const std::scoped_lock lock{mutex_};
    if (pending_.empty())
    {
        throw std::logic_error{"TestCamera: there is no pending capture"};
    }
    auto *capture = pending_.front();
    pending_.pop_front();
    return capture;
}
} // namespace Pbox::Testing
