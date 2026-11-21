// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <exception>
#include <map>
#include <string>
#include <Pbox/Imaging/Image.hpp>
#include <exec/any_sender_of.hpp>
#include <stdexec/execution.hpp>
#include "DeviceHealth.hpp"
#include "DeviceSenders.hpp"
#include "WarningSource.hpp"

namespace Pbox
{
/// A printer the system knows by its queue name, as the admin chooses it.
struct PrinterQueue
{
    std::string name;
    /// What the printer calls itself, such as "Canon SELPHY CP1500".
    std::string description;
    bool is_default{false};
    bool operator==(const PrinterQueue &) const = default;
};

/// A paper size a printer offers.
struct PaperSize
{
    /// The printer's name for it, such as "na_index-4x6_4x6in".
    std::string media;
    /// What the admin reads, such as "102 × 152 mm, randlos".
    std::string label;
    bool borderless{false};
    /// The job options that print on it. The printer settings take them as they are.
    std::map<std::string, std::string> options;
    bool operator==(const PaperSize &) const = default;
};

/// One print order. The image moves into the job, so it is never copied.
struct PrintJob
{
    EncodedImage image;
    int copies{1};
};

using PrintCompletions = stdexec::
    completion_signatures<stdexec::set_value_t(), stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>;
using PrintSender = ResultSender<>;

/**
 * What the core needs from any printer.
 *
 * Device libraries implement it, so the core never depends on CUPS.
 * Implementations must keep these promises, because shutdown relies on them:
 * - A stop request completes the job promptly with set_stopped. A printer call
 *   that is already running is left to finish inside the printer's own async
 *   scope.
 * - print() may throw instead of returning a sender. The caller treats that
 *   like a failed job.
 */
class Printer : public WarningSource
{
  public:
    Printer() = default;
    Printer(const Printer &) = delete;
    Printer &operator=(const Printer &) = delete;
    Printer(Printer &&) = delete;
    Printer &operator=(Printer &&) = delete;
    virtual ~Printer() = default;

    /// Sends the job to the printer. It completes once the printer accepted the job, not once the paper is out.
    virtual PrintSender print(PrintJob job) = 0;

    /// Reports the printer's health, with the same rules as Camera::setHealthObserver().
    virtual void setHealthObserver(HealthObserver observer) = 0;

    /**
     * Stops all printer work.
     *
     * It must complete before the printer is destroyed, because printer work
     * would otherwise outlive the printer. No other call is allowed afterwards.
     * The stop is asked for as soon as this is called, so several devices can
     * stop together.
     */
    virtual ShutdownSender shutdown() = 0;
};
} // namespace Pbox
