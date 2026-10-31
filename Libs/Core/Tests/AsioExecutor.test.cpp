// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <chrono>
#include <latch>
#include <thread>
#include <Pbox/Core/AsioExecutor.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;

TEST_CASE("post runs the task on the executor thread", "[executor]")
{
    Pbox::AsioExecutor executor{"test-core"};
    std::latch done{1};
    std::thread::id task_thread;
    executor.post([&] {
        task_thread = std::this_thread::get_id();
        done.count_down();
    });
    done.wait();
    REQUIRE(task_thread != std::this_thread::get_id());
}

TEST_CASE("postAt does not run before its deadline", "[executor]")
{
    Pbox::AsioExecutor executor{"test-core"};
    std::latch done{1};
    const auto start = Pbox::Clock::now();
    Pbox::Clock::time_point ran_at;
    executor.postAt(executor.now() + 50ms, [&] {
        ran_at = Pbox::Clock::now();
        done.count_down();
    });
    done.wait();
    REQUIRE(ran_at - start >= 50ms);
}

TEST_CASE("cancel prevents a pending timer", "[executor]")
{
    Pbox::AsioExecutor executor{"test-core"};
    std::atomic_bool ran{false};
    const auto id = executor.postAt(executor.now() + 200ms, [&] { ran = true; });
    REQUIRE(executor.cancel(id));
    std::this_thread::sleep_for(300ms);
    REQUIRE_FALSE(ran);
    REQUIRE_FALSE(executor.cancel(id));
}

TEST_CASE("stop with pending timers returns promptly", "[executor]")
{
    Pbox::AsioExecutor executor{"test-core"};
    std::atomic_int ran{0};
    for (int i = 0; i < 10; ++i)
    {
        executor.postAt(executor.now() + 10s, [&] { ++ran; });
    }
    const auto start = Pbox::Clock::now();
    executor.stop();
    REQUIRE(Pbox::Clock::now() - start < 500ms);
    REQUIRE(ran == 0);
}

TEST_CASE("tasks posted after stop are dropped", "[executor]")
{
    Pbox::AsioExecutor executor{"test-core"};
    executor.stop();
    std::atomic_bool ran{false};
    executor.post([&] { ran = true; });
    std::this_thread::sleep_for(50ms);
    REQUIRE_FALSE(ran);
}
