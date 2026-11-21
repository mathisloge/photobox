// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <deque>
#include <exception>
#include <vector>
#include <Pbox/Core/Printer.hpp>

namespace Pbox::Testing
{
namespace Detail
{
template <class Receiver>
struct TestPrintOperation;
template <class Device, class Pending, class Receiver>
struct PendingOperation;
} // namespace Detail

/**
 * A printer the test drives by hand.
 *
 * Jobs wait until the test completes or fails them, so a test decides exactly
 * when the printer answers. Like TestCamera, it is not thread-safe and must
 * only be used from the test's thread.
 */
class TestPrinter final : public Printer
{
  public:
    TestPrinter() = default;
    /// Terminates if a job is still pending, because it would be left dangling.
    ~TestPrinter() override;

    PrintSender print(PrintJob job) override;
    void setHealthObserver(HealthObserver observer) override;
    /// Reports a new health, as a printer that ran out of paper does.
    void setHealth(DeviceHealth health);
    void setWarningObserver(WarningObserver observer) override;
    /// What the printer warns about from now on. The warning observer hears of it at once.
    void setWarnings(std::vector<GuestWarning> warnings);
    /// Whether someone still listens to the warnings, so a test can see that the box let go of them.
    bool hasWarningObserver() const;
    /// Nothing runs in the background, so there is nothing to wait for.
    ShutdownSender shutdown() override;

    std::size_t pendingJobs() const;
    /// Every job print() returned a sender for, including the ones answered or stopped since.
    std::size_t receivedJobs() const;
    /// The job the printer received first and has not answered yet.
    const PrintJob &oldestJob() const;

    /// The printer accepts the oldest pending job.
    void completeJob();
    void failJob(std::exception_ptr error);
    /// The next call to print() throws instead of returning a sender.
    void refuseNextJob();

  private:
    template <class Receiver>
    friend struct Detail::TestPrintOperation;
    template <class Device, class Pending, class Receiver>
    friend struct Detail::PendingOperation;

    /// The part of a print operation the printer needs to finish it.
    struct PendingJob
    {
        PendingJob() = default;
        PendingJob(const PendingJob &) = delete;
        PendingJob &operator=(const PendingJob &) = delete;
        PendingJob(PendingJob &&) = delete;
        PendingJob &operator=(PendingJob &&) = delete;
        virtual ~PendingJob() = default;
        virtual const PrintJob &job() const noexcept = 0;
        virtual void complete() noexcept = 0;
        virtual void fail(std::exception_ptr error) noexcept = 0;
    };

    void enqueue(PendingJob &job);
    /// Returns false if the job was already answered.
    bool remove(PendingJob &job);
    PendingJob &takeOldest();

    std::deque<PendingJob *> pending_;
    HealthObserver health_observer_;
    DeviceHealth health_{DeviceHealth::Ok};
    WarningObserver warning_observer_;
    std::vector<GuestWarning> warnings_;
    bool refuse_next_job_{false};
    std::size_t received_jobs_{0};
};
} // namespace Pbox::Testing
