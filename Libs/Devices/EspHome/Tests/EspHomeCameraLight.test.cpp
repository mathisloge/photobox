// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <string>
#include <vector>
#include <Pbox/Devices/EspHome/EspHomeCameraLight.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>
#include "FakeEspHome.hpp"
#include "Waiting.hpp"

using namespace std::chrono_literals;
using Pbox::CameraLightEffect;
using Pbox::Testing::within;

TEST_CASE("the camera ring gets its effects", "[esphome][camera]")
{
    Pbox::Testing::FakeEspHome device;
    Pbox::EspHomeCameraLight ring{{.url = device.url()}};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    ring.show(CameraLightEffect::Countdown);
    REQUIRE(within(2s, [&] { return device.posts().size() == 1; }));
    ring.show(CameraLightEffect::Capture);
    REQUIRE(within(2s, [&] { return device.posts().size() == 2; }));
    ring.show(CameraLightEffect::Off);
    REQUIRE(within(2s, [&] { return device.posts().size() == 3; }));
    REQUIRE(device.posts() == std::vector<std::string>{"/light/CameraLensLight/turn_on?effect=Countdown",
                                                       "/light/CameraLensLight/turn_on?effect=Capture",
                                                       "/light/CameraLensLight/turn_off"});
    stdexec::sync_wait(ring.shutdown());
}

TEST_CASE("an effect asked for before the ring is reached is sent once it is", "[esphome][camera]")
{
    Pbox::Testing::FakeEspHome device;
    Pbox::EspHomeCameraLight ring{{.url = device.url()}};
    ring.show(CameraLightEffect::Capture);
    REQUIRE(within(2s, [&] { return not device.posts().empty(); }));
    REQUIRE(device.posts().back() == "/light/CameraLensLight/turn_on?effect=Capture");
    stdexec::sync_wait(ring.shutdown());
}
