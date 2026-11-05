// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <exception>
#include <stdexcept>
#include <Pbox/Core/Describe.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("describe gives an exception's message", "[describe]")
{
    REQUIRE(Pbox::describe(std::make_exception_ptr(std::runtime_error{"boom"})) == "boom");
}

TEST_CASE("describe calls anything else an unknown error", "[describe]")
{
    REQUIRE(Pbox::describe(std::make_exception_ptr(42)) == "unknown error");
}
