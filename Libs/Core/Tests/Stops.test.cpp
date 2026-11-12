// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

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
