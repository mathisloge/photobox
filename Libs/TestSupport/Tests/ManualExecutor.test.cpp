// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <vector>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

using namespace std::chrono_literals;
using Pbox::Testing::ManualExecutor;

TEST_CASE("runReady runs posted tasks in order", "[manual]")
{
    ManualExecutor executor;
    std::vector<int> order;
    for (int i = 1; i <= 3; ++i)
    {
        executor.post([&order, i] { order.push_back(i); });
    }
    REQUIRE(executor.runReady() == 3);
    REQUIRE(order == std::vector{1, 2, 3});
}

TEST_CASE("timers fire only when virtual time reaches them", "[manual]")
{
    ManualExecutor executor;
    bool ran{false};
    executor.postAt(executor.now() + 5s, [&] { ran = true; });
    executor.advanceBy(4s);
    REQUIRE_FALSE(ran);
    executor.advanceBy(1s);
    REQUIRE(ran);
}

TEST_CASE("timers fire in deadline order", "[manual]")
{
    ManualExecutor executor;
    std::vector<int> order;
    executor.postAt(executor.now() + 3s, [&] { order.push_back(3); });
    executor.postAt(executor.now() + 1s, [&] { order.push_back(1); });
    executor.postAt(executor.now() + 2s, [&] { order.push_back(2); });
    executor.advanceBy(3s);
    REQUIRE(order == std::vector{1, 2, 3});
}

TEST_CASE("a timer scheduled by a timer inside the window fires in the same advance", "[manual]")
{
    ManualExecutor executor;
    const auto start = executor.now();
    int fired{0};
    executor.postAt(start + 1s, [&] {
        ++fired;
        executor.postAt(executor.now() + 1s, [&] { ++fired; });
    });
    executor.advanceBy(3s);
    REQUIRE(fired == 2);
    REQUIRE(executor.now() == start + 3s);
}

TEST_CASE("schedule_after on a manual scheduler completes without real waiting", "[manual]")
{
    ManualExecutor executor;
    const Pbox::ExecutorScheduler scheduler{executor};
    exec::async_scope scope;
    bool done{false};
    scope.spawn(scheduler.schedule_after(1h) | stdexec::then([&] { done = true; }));
    const auto real_start = std::chrono::steady_clock::now();
    executor.advanceBy(1h);
    REQUIRE(done);
    REQUIRE(std::chrono::steady_clock::now() - real_start < 100ms);
}

TEST_CASE("cancel removes a pending timer", "[manual]")
{
    ManualExecutor executor;
    bool ran{false};
    const auto id = executor.postAt(executor.now() + 1s, [&] { ran = true; });
    REQUIRE(executor.pendingTimers() == 1);
    REQUIRE(executor.cancel(id));
    REQUIRE(executor.pendingTimers() == 0);
    executor.advanceBy(2s);
    REQUIRE_FALSE(ran);
}

TEST_CASE("a stopped timer sender completes stopped and leaves no timer behind", "[manual]")
{
    ManualExecutor executor;
    const Pbox::ExecutorScheduler scheduler{executor};
    exec::async_scope scope;
    bool stopped{false};
    scope.spawn(scheduler.schedule_after(1h) | stdexec::upon_stopped([&] { stopped = true; }));
    executor.runReady();
    REQUIRE(executor.pendingTimers() == 1);
    scope.request_stop();
    executor.runReady();
    REQUIRE(stopped);
    REQUIRE(executor.pendingTimers() == 0);
}

TEST_CASE("timers with the same deadline run in posting order", "[manual]")
{
    ManualExecutor executor;
    std::vector<int> order;
    for (int i = 1; i <= 3; ++i)
    {
        executor.postAt(executor.now() + 1s, [&order, i] { order.push_back(i); });
    }
    executor.advanceBy(1s);
    REQUIRE(order == std::vector{1, 2, 3});
}

TEST_CASE("virtual time never moves backwards", "[manual]")
{
    ManualExecutor executor;
    executor.advanceBy(5s);
    const auto before = executor.now();
    executor.advanceBy(-1s);
    REQUIRE(executor.now() == before);
}
