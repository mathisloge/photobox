// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdexcept>
#include <tuple>
#include <utility>
#include <Pbox/Core/Stops.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("a stop reaches the source it is forwarded to", "[stops]")
{
    stdexec::inplace_stop_source outer;
    stdexec::inplace_stop_source inner;
    stdexec::inplace_stop_callback<Pbox::ForwardStop> forward{outer.get_token(), Pbox::ForwardStop{&inner}};

    REQUIRE_FALSE(inner.stop_requested());
    outer.request_stop();
    REQUIRE(inner.stop_requested());
}

TEST_CASE("a sender that finishes counts as completed", "[stops]")
{
    REQUIRE(std::get<0>(*stdexec::sync_wait(Pbox::completed(stdexec::just()))) == true);
}

TEST_CASE("a stopped sender counts as not completed", "[stops]")
{
    REQUIRE(std::get<0>(*stdexec::sync_wait(Pbox::completed(stdexec::just_stopped()))) == false);
}

TEST_CASE("a failure passes through completed", "[stops]")
{
    // A sender that only fails has no value for sync_wait, so this one fails after a value.
    auto failing = stdexec::just() | stdexec::then([] { throw std::runtime_error{"boom"}; });
    REQUIRE_THROWS_AS(stdexec::sync_wait(Pbox::completed(std::move(failing))), std::runtime_error);
}
