// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <thread>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/timed_scheduler.hpp>
#include <exec/when_any.hpp>
#include <stdexec/execution.hpp>

using namespace std::chrono_literals;

TEST_CASE("ExecutorScheduler satisfies exec::timed_scheduler", "[scheduler]")
{
    STATIC_REQUIRE(exec::timed_scheduler<Pbox::ExecutorScheduler>);
}

TEST_CASE("schedule completes on the executor thread", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    auto [thread] =
        stdexec::sync_wait(scheduler.schedule() | stdexec::then([] { return std::this_thread::get_id(); })).value();
    REQUIRE(thread != std::this_thread::get_id());
}

TEST_CASE("schedule_after completes after the delay on the executor", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    const auto start = Pbox::Clock::now();
    auto [thread] =
        stdexec::sync_wait(scheduler.schedule_after(30ms) | stdexec::then([] { return std::this_thread::get_id(); }))
            .value();
    REQUIRE(Pbox::Clock::now() - start >= 30ms);
    REQUIRE(thread != std::this_thread::get_id());
}

TEST_CASE("schedule_after completes stopped when stop is requested", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    const auto start = Pbox::Clock::now();
    stdexec::sync_wait(exec::when_any(scheduler.schedule_after(10s), scheduler.schedule_after(20ms)));
    REQUIRE(Pbox::Clock::now() - start < 1s);
}

TEST_CASE("schedule_at in the past completes right away", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    const auto start = Pbox::Clock::now();
    stdexec::sync_wait(scheduler.schedule_at(scheduler.now() - 1s));
    REQUIRE(Pbox::Clock::now() - start < 100ms);
}
