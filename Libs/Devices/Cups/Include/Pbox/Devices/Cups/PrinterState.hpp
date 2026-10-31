// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include <vector>
#include <Pbox/Core/DeviceHealth.hpp>

namespace Pbox
{
/// What a printer reports about itself, as far as the box cares.
struct PrinterState
{
    DeviceHealth health{DeviceHealth::Connecting};
    /// Empty while the printer is fine. Otherwise the reasons it gave, for the log and the status page.
    std::string problem;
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
} // namespace Pbox
