// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TestTarget.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include "PendingOperation.hpp"

namespace Pbox::Testing
{
namespace Detail
{
template <class Receiver>
struct TestUploadOperation final : PendingOperation<TestTarget, TestTarget::PendingUpload, Receiver>
{
    TestUploadOperation(TestTarget &target, Upload request, Receiver receiver)
        : PendingOperation<TestTarget, TestTarget::PendingUpload, Receiver>{target, std::move(receiver)}
        , request{std::move(request)}
    {}

    Upload request;

    const Upload &upload() const noexcept override
    {
        return request;
    }

    void complete() noexcept override
    {
        this->device->completed_.push_back(request.remote_path);
        this->finish(stdexec::set_value);
    }

    void fail(std::exception_ptr error) noexcept override
    {
        this->finish(stdexec::set_error, std::move(error));
    }
};
} // namespace Detail

namespace
{
struct TestUploadSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(),
                                                                 stdexec::set_error_t(std::exception_ptr),
                                                                 stdexec::set_stopped_t()>;

    TestTarget *target;
    Upload request;

    template <stdexec::receiver Receiver>
    Detail::TestUploadOperation<Receiver> connect(Receiver receiver) &&
    {
        return Detail::TestUploadOperation<Receiver>{*target, std::move(request), std::move(receiver)};
    }
};
} // namespace

TestTarget::~TestTarget()
{
    if (not pending_.empty())
    {
        std::fputs("TestTarget destroyed with pending uploads. Complete or stop them first.\n", stderr);
        std::terminate();
    }
}

UploadSender TestTarget::upload(Upload upload)
{
    return TestUploadSender{this, std::move(upload)};
}

ShutdownSender TestTarget::shutdown()
{
    return stdexec::just();
}

std::size_t TestTarget::pendingUploads() const
{
    return pending_.size();
}

const Upload &TestTarget::oldestUpload() const
{
    if (pending_.empty())
    {
        throw std::logic_error{"TestTarget: there is no pending upload"};
    }
    return pending_.front()->upload();
}

void TestTarget::completeUpload()
{
    takeOldest().complete();
}

void TestTarget::failUpload(std::exception_ptr error)
{
    takeOldest().fail(std::move(error));
}

const std::vector<std::string> &TestTarget::completed() const
{
    return completed_;
}

void TestTarget::enqueue(PendingUpload &upload)
{
    pending_.push_back(&upload);
}

bool TestTarget::remove(PendingUpload &upload)
{
    const auto it = std::ranges::find(pending_, &upload);
    if (it == pending_.end())
    {
        return false;
    }
    pending_.erase(it);
    return true;
}

TestTarget::PendingUpload &TestTarget::takeOldest()
{
    if (pending_.empty())
    {
        throw std::logic_error{"TestTarget: there is no pending upload"};
    }
    auto *upload = pending_.front();
    pending_.pop_front();
    return *upload;
}
} // namespace Pbox::Testing
