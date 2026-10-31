// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <Pbox/Settings/PhotoboxConfig.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;

TEST_CASE("event settings become the core config", "[settings][config]")
{
    Pbox::EventSettings event;
    event.countdown = 5s;
    event.preview_duration = 8s;
    event.capture_timeout = 12s;
    event.camera_recovery_timeout = 40s;
    event.sessions = {{.id = "single", .name = "Einzelfoto", .color = {0xC2185B}},
                      {.id = "duo", .name = "Zu zweit", .color = {0x00897B}}};

    const auto config = Pbox::toPhotoboxConfig(event, {1280, 720});
    REQUIRE(config.sessions.size() == 2);
    REQUIRE(config.sessions[1].id == "duo");
    REQUIRE(config.sessions[1].name == "Zu zweit");
    REQUIRE(config.sessions[1].color_rgb == 0x00897B);
    REQUIRE(config.countdown == 5s);
    REQUIRE(config.preview_duration == 8s);
    REQUIRE(config.capture_timeout == 12s);
    REQUIRE(config.camera_recovery_timeout == 40s);
    REQUIRE(config.preview_size == Pbox::Size{1280, 720});
}
