// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Peripherals.hpp"
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>

TEST_CASE("a second camera light is left out and shown", "[box][status]")
{
    Pbox::BuiltDevices devices;
    // Nothing listens there, so the light only tries to connect until it is shut down.
    const std::vector<Pbox::EspHomeSettings> settings{
        {.id = "ring", .kind = Pbox::EspHomeKind::CameraLight, .url = "http://127.0.0.1:9"},
        {.id = "ring-2", .kind = Pbox::EspHomeKind::CameraLight, .url = "http://127.0.0.1:9"}};
    Pbox::addPeripherals(devices, settings);
    REQUIRE(devices.camera_light != nullptr);
    REQUIRE(devices.camera_light_id == "ring");
    REQUIRE(devices.left_out.size() == 1);
    REQUIRE(devices.left_out.front().name == "ring-2");
    REQUIRE(devices.left_out.front().kind == Pbox::DeviceKind::CameraLight);
    REQUIRE(devices.left_out.front().detail == "only one camera light is used");
    stdexec::sync_wait(devices.camera_light->shutdown());
}
