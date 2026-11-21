// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include <vector>
#include <Pbox/Core/DeviceHealth.hpp>
#include <Pbox/Core/GuestWarning.hpp>

namespace Pbox
{
/// What a printer reports about itself, as far as the box cares.
struct PrinterState
{
    DeviceHealth health{DeviceHealth::Connecting};
    /// Empty while the printer is fine. Otherwise the reasons it gave, for the log and the status page.
    std::string problem;
    /// The printer has no paper, which guests can tell the staff about.
    bool out_of_paper{false};
    /// The printer has some other problem, or is stopped for no reason it gave.
    bool other_problem{false};
    bool operator==(const PrinterState &) const = default;
};

/**
 * Turns an IPP printer-state and its printer-state-reasons into a health.
 *
 * A stopped printer, or any reason other than "none", is a problem. Reasons
 * that end in "-report" or "-warning" are only hints, such as low toner, and
 * are left out, except "offline-report", which is how CUPS says a printer was
 * unplugged. The reasons CUPS sets during every normal print are left out too.
 */
PrinterState printerState(int ipp_state, const std::vector<std::string> &reasons);

/// The guest warnings one check of the printer asks for: cups.no-paper, cups.problem, both or none.
std::vector<GuestWarning> printerWarnings(const PrinterState &state);

/**
 * The warnings to show after a check: those of current that previous had too, or that are shown already.
 *
 * A reason that shows up in one check only, or flaps, never reaches guests. Warnings are compared by id. The
 * result keeps the order and texts of current.
 */
std::vector<GuestWarning> steadyWarnings(const std::vector<GuestWarning> &shown,
                                         const std::vector<GuestWarning> &previous,
                                         const std::vector<GuestWarning> &current);
} // namespace Pbox
