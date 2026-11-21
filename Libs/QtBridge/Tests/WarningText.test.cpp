// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WarningText.hpp"
#include <QLocale>
#include <QString>
#include <cstdint>
#include <string>
#include <Pbox/Core/GuestWarning.hpp>
#include <catch2/catch_test_macros.hpp>

using Pbox::GuestWarning;
using Pbox::Ui::warningText;

namespace
{
GuestWarning lowSpace(double gigabytes)
{
    auto text =
        PBOX_WARNING_TEXT("EventStorage", "Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid.");
    text.values = {gigabytes};
    return {.id = "storage.low-space", .importance = Pbox::WarningImportance::Notice, .text = std::move(text)};
}
} // namespace

TEST_CASE("a warning reads as its German source", "[qt][warning]")
{
    const GuestWarning warning{
        .id = "cups.no-paper",
        .importance = Pbox::WarningImportance::Problem,
        .text =
            PBOX_WARNING_TEXT("CupsPrinter", "Der Drucker hat kein Papier mehr. Bitte sagt dem Personal Bescheid.")};
    REQUIRE(warningText(warning) ==
            QStringLiteral("Der Drucker hat kein Papier mehr. Bitte sagt dem Personal Bescheid."));
}

TEST_CASE("a staff hint reads as its German source", "[qt][warning]")
{
    const auto hint = PBOX_WARNING_TEXT("CupsPrinter", "Papier einlegen. Die Drucke kommen danach von selbst.");
    REQUIRE(warningText(hint) == QStringLiteral("Papier einlegen. Die Drucke kommen danach von selbst."));
}

TEST_CASE("values fill the placeholders", "[qt][warning]")
{
    REQUIRE(warningText(lowSpace(1.4)) ==
            QStringLiteral("Speicher fast voll: noch 1,4 GB frei. Bitte sagt dem Personal Bescheid."));

    auto text = PBOX_WARNING_TEXT("Test", "%1 von %2");
    text.values = {std::string{"a"}, std::int64_t{3}};
    REQUIRE(warningText({.id = "test", .text = text}) == QStringLiteral("a von 3"));
}

TEST_CASE("a value that looks like a placeholder is not filled in again", "[qt][warning]")
{
    auto text = PBOX_WARNING_TEXT("Test", "%1 und %2");
    text.values = {std::string{"%2"}, std::string{"b"}};
    REQUIRE(warningText({.id = "test", .text = text}) == QStringLiteral("%2 und b"));
}

TEST_CASE("warning values read German whatever the locale", "[qt][warning]")
{
    const QLocale previous;
    QLocale::setDefault(QLocale{QLocale::English});
    const auto text = warningText(lowSpace(1.4));
    QLocale::setDefault(previous);
    REQUIRE(text.contains(QStringLiteral("1,4")));
}
