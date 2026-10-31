// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EventId.hpp"
#include <set>
#include <string>
#include <catch2/catch_test_macros.hpp>

namespace
{
constexpr auto kWedding = std::chrono::year{2026} / std::chrono::November / 14;

std::string idFor(std::string_view name,
                  std::optional<std::chrono::year_month_day> date = {},
                  const std::set<std::string, std::less<>> &taken = {})
{
    return Pbox::eventIdFor(name, date, [&](std::string_view id) { return taken.contains(id); });
}
} // namespace

TEST_CASE("ids are readable ascii", "[settings][eventid]")
{
    REQUIRE(idFor("Anna & Bén's Hochzeit!", kWedding) == "2026-11-14-anna-ben-s-hochzeit");
    REQUIRE(idFor("Sommerfest 2026") == "sommerfest-2026");
}

TEST_CASE("umlauts are spelled out", "[settings][eventid]")
{
    REQUIRE(idFor("Übergröße Fußball") == "uebergroesse-fussball");
    REQUIRE(idFor("ÄÖÜ äöü") == "aeoeue-aeoeue");
    REQUIRE(idFor("GROẞ") == "gross");
}

TEST_CASE("names in other scripts are spelled out", "[settings][eventid]")
{
    REQUIRE(idFor("Ελληνικά") == "ellenika");
    REQUIRE(idFor("Свадьба") == "svad-ba");
    REQUIRE(idFor("Zażółć gęślą") == "zazolc-gesla");
    REQUIRE(idFor("婚礼") == "hun-li");
}

TEST_CASE("an id is never empty", "[settings][eventid]")
{
    REQUIRE(idFor("🎉") == "event");
    REQUIRE(idFor("") == "event");
    REQUIRE(idFor("🎉", kWedding) == "2026-11-14-event");
}

TEST_CASE("taken ids get a number", "[settings][eventid]")
{
    REQUIRE(idFor("Party", {}, {"party", "party-2"}) == "party-3");
    REQUIRE(idFor("Party", {}, {"party-2"}) == "party");
}

TEST_CASE("slashes cannot leave the events folder", "[settings][eventid]")
{
    REQUIRE(idFor("../a/b") == "a-b");
    REQUIRE(idFor("..") == "event");
}

TEST_CASE("long names are shortened", "[settings][eventid]")
{
    const auto id = idFor(std::string(300, 'a'), kWedding);
    REQUIRE(id == "2026-11-14-" + std::string(64, 'a'));
    REQUIRE(idFor(std::string(63, 'a') + " b") == std::string(63, 'a'));
}
