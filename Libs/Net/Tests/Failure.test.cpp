// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdexcept>
#include <Pbox/Net/Failure.hpp>
#include <boost/asio/error.hpp>
#include <boost/system/system_error.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("a refused connection reads as such", "[net][failure]")
{
    const boost::system::system_error refused{boost::asio::error::connection_refused};
    REQUIRE(Pbox::describeFailure(refused) == "Connection refused");
}

TEST_CASE("other failures keep their own words", "[net][failure]")
{
    REQUIRE(Pbox::describeFailure(std::runtime_error{"the event stream ended"}) == "the event stream ended");
}
