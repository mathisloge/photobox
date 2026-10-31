// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <Pbox/Devices/Cups/PrinterState.hpp>
#include <catch2/catch_test_macros.hpp>

using Pbox::DeviceHealth;
using Pbox::PrinterState;
using Pbox::printerState;

namespace
{
// The IPP values of printer-state.
constexpr int kIdle = 3;
constexpr int kProcessing = 4;
constexpr int kStopped = 5;
} // namespace

TEST_CASE("a working printer is ok", "[cups][state]")
{
    REQUIRE(printerState(kIdle, {"none"}) == PrinterState{DeviceHealth::Ok, ""});
    REQUIRE(printerState(kProcessing, {}) == PrinterState{DeviceHealth::Ok, ""});
}

TEST_CASE("stopped or empty printers are errors", "[cups][state]")
{
    REQUIRE(printerState(kStopped, {"none"}) == PrinterState{DeviceHealth::Error, "stopped"});
    REQUIRE(printerState(kIdle, {"media-empty-error", "toner-low-report"}) ==
            PrinterState{DeviceHealth::Error, "media-empty-error"});
    REQUIRE(printerState(kStopped, {"media-jam", "door-open"}) ==
            PrinterState{DeviceHealth::Error, "media-jam, door-open"});
}

TEST_CASE("warnings and reports do not count", "[cups][state]")
{
    REQUIRE(printerState(kIdle, {"toner-low-warning", "cover-open-report"}) == PrinterState{DeviceHealth::Ok, ""});
}

TEST_CASE("an unplugged printer is a problem", "[cups][state]")
{
    REQUIRE(printerState(kIdle, {"offline-report"}) == PrinterState{DeviceHealth::Error, "offline-report"});
}

TEST_CASE("a printer busy with a normal print is ok", "[cups][state]")
{
    REQUIRE(printerState(kProcessing, {"connecting-to-device", "cups-waiting-for-job-completed"}) ==
            PrinterState{DeviceHealth::Ok, ""});
}
