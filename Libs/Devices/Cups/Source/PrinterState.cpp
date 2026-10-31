// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/Cups/PrinterState.hpp"
#include <algorithm>
#include <array>
#include <string_view>

namespace Pbox
{
namespace
{
// The IPP value of printer-state for a printer that does not print.
constexpr int kStopped = 5;

// CUPS sets these around every normal print.
constexpr std::array<std::string_view, 2> kBusy{"connecting-to-device", "cups-waiting-for-job-completed"};

bool counts(std::string_view reason)
{
    // CUPS reports an unplugged USB printer only this way, so it is a problem despite its suffix.
    if (reason == "offline-report")
    {
        return true;
    }
    return reason != "none" and not reason.ends_with("-report") and not reason.ends_with("-warning") and
           not std::ranges::contains(kBusy, reason);
}
} // namespace

PrinterState printerState(int ipp_state, const std::vector<std::string> &reasons)
{
    std::string problem;
    for (const auto &reason : reasons)
    {
        if (counts(reason))
        {
            problem += problem.empty() ? reason : ", " + reason;
        }
    }
    if (problem.empty() and ipp_state == kStopped)
    {
        problem = "stopped";
    }
    return {.health = problem.empty() ? DeviceHealth::Ok : DeviceHealth::Error, .problem = std::move(problem)};
}
} // namespace Pbox
