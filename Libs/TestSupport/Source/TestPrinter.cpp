// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TestPrinter.hpp"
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
struct TestPrintOperation final : PendingOperation<TestPrinter, TestPrinter::PendingJob, Receiver>
{
    TestPrintOperation(TestPrinter &printer, PrintJob job, Receiver receiver)
        : PendingOperation<TestPrinter, TestPrinter::PendingJob, Receiver>{printer, std::move(receiver)}
        , print_job{std::move(job)}
    {}

    PrintJob print_job;

    const PrintJob &job() const noexcept override
    {
        return print_job;
    }

    void complete() noexcept override
    {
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
struct TestPrintSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = PrintCompletions;

    TestPrinter *printer;
    PrintJob job;

    template <stdexec::receiver Receiver>
    Detail::TestPrintOperation<Receiver> connect(Receiver receiver) &&
    {
        return Detail::TestPrintOperation<Receiver>{*printer, std::move(job), std::move(receiver)};
    }
};
} // namespace

TestPrinter::~TestPrinter()
{
    if (not pending_.empty())
    {
        std::fputs("TestPrinter destroyed with pending jobs. Complete or stop them first.\n", stderr);
        std::terminate();
    }
}

PrintSender TestPrinter::print(PrintJob job)
{
    if (std::exchange(refuse_next_job_, false))
    {
        throw std::runtime_error{"TestPrinter refused the job"};
    }
    ++received_jobs_;
    return TestPrintSender{this, std::move(job)};
}

void TestPrinter::refuseNextJob()
{
    refuse_next_job_ = true;
}

void TestPrinter::setHealthObserver(HealthObserver observer)
{
    health_observer_ = std::move(observer);
    if (health_observer_)
    {
        health_observer_(health_);
    }
}

void TestPrinter::setHealth(DeviceHealth health)
{
    health_ = health;
    if (health_observer_)
    {
        health_observer_(health);
    }
}

void TestPrinter::setWarningObserver(WarningObserver observer)
{
    warning_observer_ = std::move(observer);
    if (warning_observer_)
    {
        warning_observer_(warnings_);
    }
}

void TestPrinter::setWarnings(std::vector<GuestWarning> warnings)
{
    warnings_ = std::move(warnings);
    if (warning_observer_)
    {
        warning_observer_(warnings_);
    }
}

bool TestPrinter::hasWarningObserver() const
{
    return static_cast<bool>(warning_observer_);
}

ShutdownSender TestPrinter::shutdown()
{
    return stdexec::just();
}

std::size_t TestPrinter::pendingJobs() const
{
    return pending_.size();
}

std::size_t TestPrinter::receivedJobs() const
{
    return received_jobs_;
}

const PrintJob &TestPrinter::oldestJob() const
{
    if (pending_.empty())
    {
        throw std::logic_error{"TestPrinter: there is no pending job"};
    }
    return pending_.front()->job();
}

void TestPrinter::completeJob()
{
    takeOldest().complete();
}

void TestPrinter::failJob(std::exception_ptr error)
{
    takeOldest().fail(std::move(error));
}

void TestPrinter::enqueue(PendingJob &job)
{
    pending_.push_back(&job);
}

bool TestPrinter::remove(PendingJob &job)
{
    const auto it = std::ranges::find(pending_, &job);
    if (it == pending_.end())
    {
        return false;
    }
    pending_.erase(it);
    return true;
}

TestPrinter::PendingJob &TestPrinter::takeOldest()
{
    if (pending_.empty())
    {
        throw std::logic_error{"TestPrinter: there is no pending job"};
    }
    auto *job = pending_.front();
    pending_.pop_front();
    return *job;
}
} // namespace Pbox::Testing
