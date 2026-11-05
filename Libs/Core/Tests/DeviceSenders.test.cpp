// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <concepts>
#include <exception>
#include <Pbox/Core/DeviceSenders.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>

namespace
{
// A type-erased sender names its completions only for a receiver, and its receiver forwards a stop token.
using StoppableEnv = stdexec::env<stdexec::prop<stdexec::get_stop_token_t, stdexec::inplace_stop_token>>;
} // namespace

TEST_CASE("a ResultSender carries a value, a failure and a stop", "[senders]")
{
    STATIC_REQUIRE(std::same_as<stdexec::completion_signatures_of_t<Pbox::ResultSender<int>, StoppableEnv>,
                                stdexec::completion_signatures<stdexec::set_value_t(int),
                                                               stdexec::set_error_t(std::exception_ptr),
                                                               stdexec::set_stopped_t()>>);
    STATIC_REQUIRE(std::same_as<stdexec::completion_signatures_of_t<Pbox::ResultSender<>, StoppableEnv>,
                                stdexec::completion_signatures<stdexec::set_value_t(),
                                                               stdexec::set_error_t(std::exception_ptr),
                                                               stdexec::set_stopped_t()>>);
}
