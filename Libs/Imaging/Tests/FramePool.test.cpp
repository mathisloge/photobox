// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <optional>
#include <thread>
#include <Pbox/Imaging/FramePool.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("acquire hands out at most capacity frames", "[framepool]")
{
    Pbox::FramePool pool{{64, 48}, 2};
    auto first = pool.acquire({64, 48});
    auto second = pool.acquire({32, 24});
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    REQUIRE(second->size() == Pbox::Size{32, 24});
    REQUIRE(second->rgba().size() == 32U * 24U * 4U);
    REQUIRE_FALSE(pool.acquire({64, 48}).has_value());
    REQUIRE(pool.available() == 0);
}

TEST_CASE("a destroyed frame returns to the pool", "[framepool]")
{
    Pbox::FramePool pool{{64, 48}, 1};
    auto frame = pool.acquire({64, 48});
    const auto *address = frame->rgba().data();
    frame.reset();
    REQUIRE(pool.available() == 1);
    auto again = pool.acquire({64, 48});
    REQUIRE(again.has_value());
    REQUIRE(again->rgba().data() == address);
}

TEST_CASE("frames larger than the pool size are refused", "[framepool]")
{
    Pbox::FramePool pool{{64, 48}, 1};
    REQUIRE_FALSE(pool.acquire({65, 48}).has_value());
    REQUIRE_FALSE(pool.acquire({64, 49}).has_value());
    REQUIRE(pool.available() == 1);
}

TEST_CASE("a frame outlives its pool", "[framepool]")
{
    std::optional<Pbox::PooledFrame> frame;
    {
        Pbox::FramePool pool{{8, 8}, 1};
        frame = pool.acquire({8, 8});
    }
    frame->rgba()[0] = 42;
    REQUIRE(frame->view().rgba[0] == 42);
    frame.reset();
}

TEST_CASE("frames return from another thread", "[framepool]")
{
    Pbox::FramePool pool{{8, 8}, 2};
    auto frame = pool.acquire({8, 8});
    {
        std::jthread consumer{[moved = std::move(*frame)]() mutable { auto drop = std::move(moved); }};
    }
    frame.reset();
    REQUIRE(pool.available() == 2);
}

TEST_CASE("the pool reports its max size", "[framepool]")
{
    const Pbox::FramePool pool{{640, 480}, 1};
    REQUIRE(pool.maxSize() == Pbox::Size{640, 480});
}
