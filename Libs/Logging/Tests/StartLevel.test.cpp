// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "StartLevel.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("the trace levels can be asked for", "[logging]")
{
    REQUIRE(Pbox::logLevelFrom("trace_l1") == quill::LogLevel::TraceL1);
    REQUIRE(Pbox::logLevelFrom("TRACE_L3") == quill::LogLevel::TraceL3);
    REQUIRE(Pbox::logLevelFrom("info") == quill::LogLevel::Info);
}

TEST_CASE("nothing or a typo keeps debug", "[logging]")
{
    REQUIRE(Pbox::logLevelFrom(nullptr) == quill::LogLevel::Debug);
    REQUIRE(Pbox::logLevelFrom("trase") == quill::LogLevel::Debug);
    // quill would throw on Backtrace when the first logger starts, which would stop the box.
    REQUIRE(Pbox::logLevelFrom("backtrace") == quill::LogLevel::Debug);
    REQUIRE(Pbox::logLevelFrom("none") == quill::LogLevel::Debug);
}
