// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <Pbox/Logging/Logger.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Loggers are shared by name", "[logging]")
{
    Pbox::setupLogging();
    auto *first = Pbox::createLogger("camera");
    auto *second = Pbox::createLogger("camera");
    auto *other = Pbox::createLogger("printer");
    REQUIRE(first != nullptr);
    REQUIRE(first == second);
    REQUIRE(first != other);
}

TEST_CASE("Setting up logging twice is harmless", "[logging]")
{
    Pbox::setupLogging();
    Pbox::setupLogging();
    REQUIRE(Pbox::createLogger("general") != nullptr);
}
