// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <Pbox/Core/CameraSettings.hpp>
#include <Pbox/Devices/GPhoto2/SettingNames.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("each curated setting has candidate names", "[gphoto2]")
{
    for (const auto id : Pbox::kCuratedSettings)
    {
        REQUIRE_FALSE(Pbox::GPhoto2::namesFor(id).empty());
    }
}

TEST_CASE("aperture prefers aperture over f-number", "[gphoto2]")
{
    const auto names = Pbox::GPhoto2::namesFor("aperture");
    REQUIRE(names.size() >= 2);
    REQUIRE(names[0] == "aperture");
    REQUIRE(names[1] == "f-number");
}

TEST_CASE("unknown ids have no names", "[gphoto2]")
{
    REQUIRE(Pbox::GPhoto2::namesFor("nope").empty());
}
