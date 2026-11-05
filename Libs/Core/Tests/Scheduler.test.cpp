// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <concepts>
#include <thread>
#include <utility>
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
    REQUIRE(Pbox::Clock::now() - start < 1s);
}

TEST_CASE("the race in when_any is won by the earlier timer", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    auto [winner] = stdexec::sync_wait(exec::when_any(scheduler.schedule_after(10s) | stdexec::then([] { return 1; }),
                                                      scheduler.schedule_after(20ms) | stdexec::then([] { return 2; })))
                        .value();
    REQUIRE(winner == 2);
}

TEST_CASE("schedule_after measures its delay from when it starts", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    auto sender = scheduler.schedule_after(100ms);
    std::this_thread::sleep_for(100ms);
    const auto start = Pbox::Clock::now();
    stdexec::sync_wait(std::move(sender));
    REQUIRE(Pbox::Clock::now() - start >= 100ms);
}

TEST_CASE("timers are safe on an executor with many threads", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-workers", 8};
    const Pbox::ExecutorScheduler scheduler{executor};
    for (int i = 0; i < 2000; ++i)
    {
        stdexec::sync_wait(scheduler.schedule_at(scheduler.now() - 1s));
        stdexec::sync_wait(scheduler.schedule_after(0s));
        stdexec::sync_wait(exec::when_any(scheduler.schedule_after(1h), scheduler.schedule_after(0s)));
    }
    SUCCEED("no crash and no sanitizer report");
}

TEST_CASE("a stop requested before the timer starts completes stopped", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    stdexec::inplace_stop_source source;
    source.request_stop();
    const auto start = Pbox::Clock::now();
    auto result = stdexec::sync_wait(
        stdexec::write_env(scheduler.schedule_after(1h), stdexec::prop{stdexec::get_stop_token, source.get_token()}));
    REQUIRE_FALSE(result.has_value());
    REQUIRE(Pbox::Clock::now() - start < 1s);
}

namespace
{
// Awaits the scheduler's own timer, so the task's hop back to it is tested too.
stdexec::task<std::thread::id> whereTheTaskResumes(Pbox::ExecutorScheduler scheduler)
{
    co_await scheduler.schedule_after(5ms);
    co_return std::this_thread::get_id();
}

using UnstoppableEnv = stdexec::env<stdexec::prop<stdexec::get_stop_token_t, stdexec::never_stop_token>>;
} // namespace

TEST_CASE("a stdexec::task resumes on the ExecutorScheduler", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    auto [executor_thread] =
        stdexec::sync_wait(scheduler.schedule() | stdexec::then([] { return std::this_thread::get_id(); })).value();
    auto [resumed_on] = stdexec::sync_wait(stdexec::starts_on(scheduler, whereTheTaskResumes(scheduler))).value();
    REQUIRE(resumed_on == executor_thread);
}

TEST_CASE("schedule under an unstoppable token can only complete with a value", "[scheduler]")
{
    using Schedule = decltype(std::declval<const Pbox::ExecutorScheduler &>().schedule());
    STATIC_REQUIRE(std::same_as<stdexec::completion_signatures_of_t<Schedule, UnstoppableEnv>,
                                stdexec::completion_signatures<stdexec::set_value_t()>>);
}

TEST_CASE("a stop still ends a waiting schedule", "[scheduler]")
{
    Pbox::AsioExecutor executor{"test-core"};
    const Pbox::ExecutorScheduler scheduler{executor};
    stdexec::inplace_stop_source source;
    source.request_stop();
    auto result = stdexec::sync_wait(
        stdexec::write_env(scheduler.schedule(), stdexec::prop{stdexec::get_stop_token, source.get_token()}));
    REQUIRE_FALSE(result.has_value());
}
