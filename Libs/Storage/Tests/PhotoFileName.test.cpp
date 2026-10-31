// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstdlib>
#include <Pbox/Storage/PhotoFileName.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
// The tests run with TZ=UTC, so local time is UTC here.
constexpr auto kStart = std::chrono::sys_days{std::chrono::year{2026} / 11 / 14} + std::chrono::hours{20} +
                        std::chrono::minutes{15} + std::chrono::seconds{3};
} // namespace

TEST_CASE("names follow the session and its start", "[storage][name]")
{
    REQUIRE(Pbox::photoFileName({.session_id = "single", .started = kStart, .part = "photo"}) ==
            "2026-11-14_20-15-03_single_photo.jpg");
    REQUIRE(Pbox::photoFileName(
                {.session_id = "duo", .started = kStart + std::chrono::milliseconds{900}, .part = "shot-2"}) ==
            "2026-11-14_20-15-03_duo_shot-2.jpg");
}

TEST_CASE("names use the zone from TZ", "[storage][name]")
{
    // Puts the tests' zone back, whatever happens below.
    struct RestoreUtc
    {
        RestoreUtc() = default;
        RestoreUtc(const RestoreUtc &) = delete;
        RestoreUtc &operator=(const RestoreUtc &) = delete;
        RestoreUtc(RestoreUtc &&) = delete;
        RestoreUtc &operator=(RestoreUtc &&) = delete;
        ~RestoreUtc()
        {
            ::setenv("TZ", "UTC", 1);
        }
    } restore;
    ::setenv("TZ", "Europe/Berlin", 1);
    // Berlin is an hour ahead of UTC in November.
    REQUIRE(Pbox::photoFileName({.session_id = "single", .started = kStart, .part = "photo"}) ==
            "2026-11-14_21-15-03_single_photo.jpg");
}

TEST_CASE("odd session ids become safe names", "[storage][name]")
{
    // The umlaut is two bytes, so it becomes two dashes.
    REQUIRE(Pbox::photoFileName({.session_id = "a/b ü", .started = kStart, .part = "photo"}) ==
            "2026-11-14_20-15-03_a-b---_photo.jpg");
}
