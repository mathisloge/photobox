// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <Pbox/Core/WarningBoard.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
using Pbox::GuestWarning;
using Pbox::WarningBoard;
using Pbox::WarningChannel;

GuestWarning warning(const std::string &id)
{
    return {.id = id, .importance = Pbox::WarningImportance::Problem, .text = PBOX_WARNING_TEXT("Test", id)};
}

// One delivery the board made.
struct Delivered
{
    std::uint64_t channel;
    std::optional<std::vector<GuestWarning>> warnings;
};

// Keeps every delivery. Deliveries may come from any thread, and the test reads them on its own.
struct Recorder
{
    Pbox::WarningDelivery delivery()
    {
        return [this](std::uint64_t channel, std::optional<std::vector<GuestWarning>> warnings) {
            const std::scoped_lock lock{mutex};
            delivered.push_back({.channel = channel, .warnings = std::move(warnings)});
        };
    }

    std::vector<Delivered> all() const
    {
        const std::scoped_lock lock{mutex};
        return delivered;
    }

    std::size_t count() const
    {
        const std::scoped_lock lock{mutex};
        return delivered.size();
    }

    mutable std::mutex mutex;
    std::vector<Delivered> delivered;
};
} // namespace

TEST_CASE("a channel delivers its whole set", "[warnings][board]")
{
    Recorder recorder;
    WarningBoard board{recorder.delivery()};
    auto channel = board.open();
    channel.publish({warning("a"), warning("b")});
    const auto delivered = recorder.all();
    REQUIRE(delivered.size() == 1);
    REQUIRE(delivered.front().warnings == std::vector{warning("a"), warning("b")});
}

TEST_CASE("a dropped channel takes its set back", "[warnings][board]")
{
    Recorder recorder;
    WarningBoard board{recorder.delivery()};
    std::optional<WarningChannel> channel{board.open()};
    channel->publish({warning("a")});
    channel.reset();
    const auto delivered = recorder.all();
    REQUIRE(delivered.size() == 2);
    REQUIRE(delivered.back().channel == delivered.front().channel);
    REQUIRE_FALSE(delivered.back().warnings.has_value());
}

TEST_CASE("a moved channel keeps one identity", "[warnings][board]")
{
    Recorder recorder;
    WarningBoard board{recorder.delivery()};
    std::optional<WarningChannel> source{board.open()};
    source->publish({warning("a")});
    WarningChannel target{std::move(*source)};
    target.publish({warning("b")});
    REQUIRE_FALSE(source->open());
    REQUIRE(target.open());
    source.reset();
    const auto delivered = recorder.all();
    REQUIRE(delivered.size() == 2);
    REQUIRE(delivered.back().channel == delivered.front().channel);
    REQUIRE(delivered.back().warnings == std::vector{warning("b")});

    // A move assignment takes the target's old set back first.
    WarningChannel other = board.open();
    other.publish({warning("c")});
    other = std::move(target);
    const auto after = recorder.all();
    REQUIRE(after.size() == 4);
    REQUIRE(after.back().channel != delivered.front().channel);
    REQUIRE_FALSE(after.back().warnings.has_value());
    other.publish({warning("d")});
    REQUIRE(recorder.all().back().channel == delivered.front().channel);
}

TEST_CASE("channels get ids of their own", "[warnings][board]")
{
    Recorder recorder;
    WarningBoard board{recorder.delivery()};
    auto first = board.open();
    auto second = board.open();
    first.publish({});
    second.publish({});
    const auto delivered = recorder.all();
    REQUIRE(delivered.size() == 2);
    REQUIRE(delivered[0].channel != delivered[1].channel);
}

TEST_CASE("a closed board delivers nothing", "[warnings][board]")
{
    Recorder recorder;
    WarningBoard board{recorder.delivery()};
    std::optional<WarningChannel> channel{board.open()};
    board.close();
    channel->publish({warning("a")});
    channel.reset();
    REQUIRE(recorder.count() == 0);
}

TEST_CASE("a channel outliving its board does nothing", "[warnings][board]")
{
    Recorder recorder;
    std::optional<WarningChannel> channel;
    {
        WarningBoard board{recorder.delivery()};
        channel = board.open();
    }
    channel->publish({warning("a")});
    channel.reset();
    REQUIRE(recorder.count() == 0);
}

TEST_CASE("a default channel is closed", "[warnings][board]")
{
    WarningChannel channel;
    REQUIRE_FALSE(channel.open());
    channel.publish({warning("a")});
}

TEST_CASE("a channel used after the board is gone reaches nothing", "[warnings][board]")
{
    // The delivery lives on the heap, so a call into it after the board is gone would show up under the sanitizers.
    auto recorder = std::make_unique<Recorder>();
    std::optional<WarningChannel> channel;
    {
        WarningBoard board{recorder->delivery()};
        channel = board.open();
        channel->publish({warning("a")});
    }
    REQUIRE(recorder->count() == 1);
    recorder.reset();
    channel->publish({warning("b")});
    channel.reset();
}

TEST_CASE("publishing on another thread races neither a drop nor a close", "[warnings][board]")
{
    Recorder recorder;
    WarningBoard board{recorder.delivery()};
    // A device publishes while it holds the lock that guards its channel, so a take-back never races a publish.
    std::mutex device_mutex;
    WarningChannel shared = board.open();
    std::atomic<std::size_t> rounds{0};
    std::atomic_bool done{false};
    std::thread publisher{[&] {
        // Its own channel races the close, because nothing guards it.
        auto own = board.open();
        while (not done)
        {
            {
                const std::scoped_lock lock{device_mutex};
                shared.publish({warning("shared")});
            }
            own.publish({warning("own")});
            ++rounds;
        }
    }};
    const auto waitRounds = [&rounds](std::size_t more) {
        const auto until = rounds.load() + more;
        while (rounds < until)
        {
            std::this_thread::yield();
        }
    };
    waitRounds(100);
    WarningChannel taken;
    {
        const std::scoped_lock lock{device_mutex};
        taken = std::move(shared);
    }
    WarningChannel moved{std::move(taken)};
    const auto shared_id = recorder.all().front().channel;
    moved = WarningChannel{};
    waitRounds(100);
    board.close();
    const auto closed_at = recorder.count();
    waitRounds(100);
    done = true;
    publisher.join();

    const auto delivered = recorder.all();
    REQUIRE(delivered.size() == closed_at);
    // The take-back came last for the shared channel, so its warnings cannot come back.
    std::optional<Delivered> last_shared;
    for (const auto &entry : delivered)
    {
        if (entry.channel == shared_id)
        {
            last_shared = entry;
        }
    }
    REQUIRE(last_shared.has_value());
    REQUIRE_FALSE(last_shared->warnings.has_value());
}
