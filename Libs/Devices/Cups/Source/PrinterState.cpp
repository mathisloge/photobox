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

bool needsPaper(std::string_view reason)
{
    return reason.starts_with("media-empty") or reason.starts_with("media-needed");
}

bool hasId(const std::vector<GuestWarning> &warnings, const std::string &id)
{
    return std::ranges::any_of(warnings, [&](const GuestWarning &warning) { return warning.id == id; });
}
} // namespace

PrinterState printerState(int ipp_state, const std::vector<std::string> &reasons)
{
    std::string problem;
    bool out_of_paper{false};
    bool other_problem{false};
    for (const auto &reason : reasons)
    {
        if (counts(reason))
        {
            (needsPaper(reason) ? out_of_paper : other_problem) = true;
            problem += problem.empty() ? reason : ", " + reason;
        }
    }
    if (problem.empty() and ipp_state == kStopped)
    {
        problem = "stopped";
        other_problem = true;
    }
    return {.health = problem.empty() ? DeviceHealth::Ok : DeviceHealth::Error,
            .problem = std::move(problem),
            .out_of_paper = out_of_paper,
            .other_problem = other_problem};
}

std::vector<GuestWarning> printerWarnings(const PrinterState &state)
{
    std::vector<GuestWarning> warnings;
    if (state.out_of_paper)
    {
        warnings.push_back(
            {.id = "cups.no-paper",
             .importance = WarningImportance::Problem,
             .text = PBOX_WARNING_TEXT("CupsPrinter",
                                       "Der Drucker hat kein Papier mehr. Bitte sagt dem Personal Bescheid."),
             .staff_hint = PBOX_WARNING_TEXT("CupsPrinter", "Papier einlegen. Die Drucke kommen danach von selbst.")});
    }
    if (state.other_problem)
    {
        warnings.push_back(
            {.id = "cups.problem",
             .importance = WarningImportance::Problem,
             .text = PBOX_WARNING_TEXT("CupsPrinter",
                                       "Der Drucker hat ein technisches Problem. Bitte sagt dem Personal Bescheid."),
             .staff_hint = PBOX_WARNING_TEXT("CupsPrinter",
                                             "Den Drucker prüfen: eingeschaltet, Kabel fest, Klappe zu. Die Drucke "
                                             "kommen danach von selbst.")});
    }
    return warnings;
}

std::vector<GuestWarning> steadyWarnings(const std::vector<GuestWarning> &shown,
                                         const std::vector<GuestWarning> &previous,
                                         const std::vector<GuestWarning> &current)
{
    std::vector<GuestWarning> steady;
    for (const auto &warning : current)
    {
        if (hasId(previous, warning.id) or hasId(shown, warning.id))
        {
            steady.push_back(warning);
        }
    }
    return steady;
}
} // namespace Pbox
