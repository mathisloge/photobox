// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdexcept>
#include <string>
#include <thread>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/Offload.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>

TEST_CASE("offload hands back the value", "[offload]")
{
    Pbox::AsioExecutor executor{"test-work"};
    std::thread::id ran_on;
    auto [result] = stdexec::sync_wait(Pbox::offload(Pbox::ExecutorScheduler{executor}, [&] {
                        ran_on = std::this_thread::get_id();
                        return 7;
                    })).value();
    REQUIRE(result == 7);
    REQUIRE(ran_on != std::this_thread::get_id());
}

TEST_CASE("offload turns a throw into text", "[offload]")
{
    Pbox::AsioExecutor executor{"test-work"};
    auto [result] = stdexec::sync_wait(Pbox::offload(Pbox::ExecutorScheduler{executor}, []() -> int {
                        throw std::runtime_error{"broken"};
                    })).value();
    REQUIRE(result == std::unexpected(std::string{"broken"}));
}

TEST_CASE("offload calls an unknown throw an unknown error", "[offload]")
{
    Pbox::AsioExecutor executor{"test-work"};
    auto [result] =
        stdexec::sync_wait(Pbox::offload(Pbox::ExecutorScheduler{executor}, []() -> int { throw 42; })).value();
    REQUIRE(result == std::unexpected(std::string{"unknown error"}));
}

TEST_CASE("a stopped offload stays stopped", "[offload]")
{
    Pbox::AsioExecutor executor{"test-work"};
    stdexec::inplace_stop_source source;
    source.request_stop();
    bool ran{false};
    auto result = stdexec::sync_wait(stdexec::write_env(Pbox::offload(Pbox::ExecutorScheduler{executor},
                                                                      [&] {
                                                                          ran = true;
                                                                          return 1;
                                                                      }),
                                                        stdexec::prop{stdexec::get_stop_token, source.get_token()}));
    REQUIRE_FALSE(result.has_value());
    REQUIRE_FALSE(ran);
}
