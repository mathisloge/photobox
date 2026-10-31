// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/Cups/PrinterState.hpp"
#include <string_view>

namespace Pbox
{
namespace
{
// The IPP value of printer-state for a printer that does not print.
constexpr int kStopped = 5;

bool counts(std::string_view reason)
{
    return reason != "none" and not reason.ends_with("-report") and not reason.ends_with("-warning");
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
