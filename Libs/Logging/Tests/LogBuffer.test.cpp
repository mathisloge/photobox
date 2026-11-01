// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <format>
#include <string>
#include <Pbox/Logging/LogBuffer.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("the log is readable before any logger exists", "[logging][buffer]")
{
    // Each test runs in a process of its own, so nothing has logged yet here.
    REQUIRE_NOTHROW(Pbox::recentLogLines());
}

TEST_CASE("the newest lines come first", "[logging][buffer]")
{
    Pbox::setupLogging();
    auto *logger = Pbox::createLogger("buffer");
    LOG_INFO(logger, "first line for the buffer");
    LOG_INFO(logger, "second line for the buffer");
    logger->flush_log();
    const auto lines = Pbox::recentLogLines();
    REQUIRE(lines.size() >= 2);
    REQUIRE(lines[0].contains("second line for the buffer"));
    REQUIRE(lines[1].contains("first line for the buffer"));
    REQUIRE_FALSE(lines[0].ends_with('\n'));
}

TEST_CASE("only the newest 500 lines are kept", "[logging][buffer]")
{
    Pbox::setupLogging();
    auto *logger = Pbox::createLogger("buffer");
    for (int line = 0; line < 600; ++line)
    {
        LOG_INFO(logger, "numbered line {}", line);
    }
    logger->flush_log();
    const auto lines = Pbox::recentLogLines();
    REQUIRE(lines.size() == Pbox::kRecentLogLines);
    REQUIRE(lines.front().ends_with("numbered line 599"));
    REQUIRE(std::ranges::none_of(lines, [](const std::string &text) { return text.ends_with("numbered line 99"); }));
    REQUIRE(lines.back().ends_with("numbered line 100"));
}
