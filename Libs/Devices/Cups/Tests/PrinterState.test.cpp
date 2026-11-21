// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <vector>
#include <Pbox/Devices/Cups/PrinterState.hpp>
#include <catch2/catch_test_macros.hpp>

using Pbox::DeviceHealth;
using Pbox::GuestWarning;
using Pbox::PrinterState;
using Pbox::printerState;
using Pbox::printerWarnings;
using Pbox::steadyWarnings;
using Pbox::WarningImportance;

namespace
{
// The IPP values of printer-state.
constexpr int kIdle = 3;
constexpr int kProcessing = 4;
constexpr int kStopped = 5;

PrinterState flagged(bool out_of_paper, bool other_problem)
{
    return {.health = DeviceHealth::Error, .problem = "", .out_of_paper = out_of_paper, .other_problem = other_problem};
}
} // namespace

TEST_CASE("a working printer is ok", "[cups][state]")
{
    REQUIRE(printerState(kIdle, {"none"}) == PrinterState{DeviceHealth::Ok, "", false, false});
    REQUIRE(printerState(kProcessing, {}) == PrinterState{DeviceHealth::Ok, "", false, false});
}

TEST_CASE("stopped or empty printers are errors", "[cups][state]")
{
    REQUIRE(printerState(kStopped, {"none"}) == PrinterState{DeviceHealth::Error, "stopped", false, true});
    REQUIRE(printerState(kIdle, {"media-empty-error", "toner-low-report"}) ==
            PrinterState{DeviceHealth::Error, "media-empty-error", true, false});
    REQUIRE(printerState(kStopped, {"media-jam", "door-open"}) ==
            PrinterState{DeviceHealth::Error, "media-jam, door-open", false, true});
}

TEST_CASE("warnings and reports do not count", "[cups][state]")
{
    REQUIRE(printerState(kIdle, {"toner-low-warning", "cover-open-report"}) ==
            PrinterState{DeviceHealth::Ok, "", false, false});
}

TEST_CASE("an unplugged printer is a problem", "[cups][state]")
{
    REQUIRE(printerState(kIdle, {"offline-report"}) ==
            PrinterState{DeviceHealth::Error, "offline-report", false, true});
}

TEST_CASE("a printer busy with a normal print is ok", "[cups][state]")
{
    REQUIRE(printerState(kProcessing, {"connecting-to-device", "cups-waiting-for-job-completed"}) ==
            PrinterState{DeviceHealth::Ok, "", false, false});
}

TEST_CASE("no paper is told apart", "[cups][state]")
{
    for (const auto *reason : {"media-empty-error", "media-needed"})
    {
        const auto state = printerState(kStopped, {reason});
        REQUIRE(state.out_of_paper);
        REQUIRE_FALSE(state.other_problem);
    }
}

TEST_CASE("other reasons are a technical problem", "[cups][state]")
{
    for (const auto &state : {printerState(kIdle, {"media-jam"}), printerState(kStopped, {"none"})})
    {
        REQUIRE(state.other_problem);
        REQUIRE_FALSE(state.out_of_paper);
    }
    const auto both = printerState(kIdle, {"media-empty-error", "door-open"});
    REQUIRE(both.out_of_paper);
    REQUIRE(both.other_problem);
}

TEST_CASE("hints raise no warning", "[cups][state]")
{
    const auto state = printerState(kIdle, {"media-empty-warning"});
    REQUIRE_FALSE(state.out_of_paper);
    REQUIRE_FALSE(state.other_problem);
    REQUIRE(printerWarnings(state).empty());
}

TEST_CASE("each flag has its warning", "[cups][state]")
{
    const GuestWarning paper{.id = "cups.no-paper",
                             .importance = WarningImportance::Problem,
                             .text = {.context = "CupsPrinter",
                                      .source = "Der Drucker hat kein Papier mehr. Bitte sagt dem Personal Bescheid."}};
    const GuestWarning problem{
        .id = "cups.problem",
        .importance = WarningImportance::Problem,
        .text = {.context = "CupsPrinter",
                 .source = "Der Drucker hat ein technisches Problem. Bitte sagt dem Personal Bescheid."}};
    const auto only_paper = printerWarnings(flagged(true, false));
    const auto only_problem = printerWarnings(flagged(false, true));
    REQUIRE(only_paper.size() == 1);
    REQUIRE(only_problem.size() == 1);
    REQUIRE(only_paper.front().id == paper.id);
    REQUIRE(only_paper.front().text == paper.text);
    REQUIRE(only_problem.front().id == problem.id);
    REQUIRE(only_problem.front().text == problem.text);
    REQUIRE(
        only_paper.front().staff_hint ==
        Pbox::WarningText{.context = "CupsPrinter", .source = "Papier einlegen. Die Drucke kommen danach von selbst."});
    REQUIRE(only_problem.front().staff_hint ==
            Pbox::WarningText{.context = "CupsPrinter",
                              .source = "Den Drucker prüfen: eingeschaltet, Kabel fest, Klappe zu. Die Drucke "
                                        "kommen danach von selbst."});
    REQUIRE(printerWarnings(flagged(true, true)).size() == 2);
    REQUIRE(printerWarnings(flagged(false, false)).empty());
}

namespace
{
GuestWarning paperWarning()
{
    return printerWarnings(flagged(true, false)).front();
}
} // namespace

TEST_CASE("a warning needs two checks in a row", "[cups][state]")
{
    const auto p = paperWarning();
    REQUIRE(steadyWarnings({}, {}, {p}).empty());
    REQUIRE(steadyWarnings({}, {p}, {p}) == std::vector{p});
    REQUIRE(steadyWarnings({p}, {p}, {}).empty());
    REQUIRE(steadyWarnings({p}, {}, {p}) == std::vector{p});
}

TEST_CASE("a flapping reason never shows", "[cups][state]")
{
    const auto p = paperWarning();
    std::vector<GuestWarning> shown;
    std::vector<GuestWarning> previous;
    for (const auto &current :
         {std::vector{p}, std::vector<GuestWarning>{}, std::vector{p}, std::vector<GuestWarning>{}})
    {
        shown = steadyWarnings(shown, previous, current);
        previous = current;
        REQUIRE(shown.empty());
    }
}
