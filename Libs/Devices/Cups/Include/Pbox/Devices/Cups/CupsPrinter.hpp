// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <Pbox/Core/Printer.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <exec/async_scope.hpp>
#include <exec/task.hpp>
#include "PrinterState.hpp"

namespace Pbox
{
namespace Detail
{
struct PrintRequest;
template <class Receiver>
struct CupsPrintOperation;
} // namespace Detail

struct CupsPrinterOptions
{
    /// A CUPS queue name, or an IPP address (anything with "://") for a printer CUPS does not know.
    std::string destination;
    /// Sent with every job, next to the number of copies.
    std::map<std::string, std::string> options{};
    std::chrono::milliseconds health_interval{10'000};
    /**
     * How long a printer may take to connect, and how long it may stay silent in total while one job or check runs.
     *
     * Long enough for a printer on the network. A shutdown or a stopped job
     * ends the wait within about a second, whatever this is.
     */
    std::chrono::milliseconds timeout{10'000};
};

/**
 * Prints through libcups.
 *
 * Every CUPS call blocks, so they all run on the printer's own thread, one
 * job at a time. A stopped job completes at once, even while CUPS is still
 * busy with it. The health is polled on the same thread and every change is
 * logged.
 */
class CupsPrinter final : public Printer
{
  public:
    CupsPrinter(ExecutorScheduler printer_thread, CupsPrinterOptions options);
    CupsPrinter(const CupsPrinter &) = delete;
    CupsPrinter &operator=(const CupsPrinter &) = delete;
    CupsPrinter(CupsPrinter &&) = delete;
    CupsPrinter &operator=(CupsPrinter &&) = delete;
    /// Terminates unless shutdown() has completed, because printer work would outlive the printer.
    ~CupsPrinter() override;

    PrintSender print(PrintJob job) override;
    void setHealthObserver(HealthObserver observer) override;
    ShutdownSender shutdown() override;

  private:
    template <class Receiver>
    friend struct Detail::CupsPrintOperation;

    void submit(std::shared_ptr<Detail::PrintRequest> request);
    /// Blocks. Throws with the printer's own reason when the job does not get through or was stopped.
    void send(const Detail::PrintRequest &request) const;
    /// Blocks. Never throws, because an unreachable printer is a state, not an error.
    PrinterState check() const;
    exec::task<void> watchHealth();
    void report(PrinterState state);

    ExecutorScheduler printer_thread_;
    CupsPrinterOptions options_;
    std::mutex health_mutex_;
    PrinterState health_;
    HealthObserver observer_;
    std::atomic_bool shut_down_{false};
    // Read on the printer thread between and during CUPS calls, so a shutdown does not wait for a slow printer.
    std::atomic_bool stopping_{false};
    // The cancel flag libcups checks while it connects. It only ever changes from 0 to 1.
    mutable int cancel_{0};
    exec::async_scope scope_;
};
} // namespace Pbox
