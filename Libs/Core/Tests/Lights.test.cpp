// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <optional>
#include <string>
#include <Pbox/Core/Lights.hpp>
#include <Pbox/Testing/TestBuzzer.hpp>
#include <catch2/catch_test_macros.hpp>

using Pbox::BuzzerLight;
using Pbox::CameraLightEffect;
using Pbox::GuestScreen;

namespace
{
Pbox::GuestState stateOf(GuestScreen screen,
                         std::optional<std::string> active = std::nullopt,
                         std::optional<Pbox::PrintOffer> print = std::nullopt)
{
    Pbox::GuestState state;
    state.screen = screen;
    state.active_session = std::move(active);
    state.session.print = print;
    state.camera_health = Pbox::DeviceHealth::Ok;
    return state;
}
} // namespace

TEST_CASE("buzzer lights follow the rules", "[lights]")
{
    auto no_camera = stateOf(GuestScreen::Idle);
    no_camera.camera_health = Pbox::DeviceHealth::Error;
    REQUIRE(Pbox::buzzerLight(no_camera, "single") == BuzzerLight::Off);
    REQUIRE(Pbox::buzzerLight(stateOf(GuestScreen::Idle), "single") == BuzzerLight::Idle);
    for (const auto screen : {GuestScreen::Countdown,
                              GuestScreen::Capturing,
                              GuestScreen::ShotPreview,
                              GuestScreen::WaitingForPress,
                              GuestScreen::WaitingForCamera,
                              GuestScreen::Processing})
    {
        REQUIRE(Pbox::buzzerLight(stateOf(screen, "single"), "single") == BuzzerLight::Countdown);
        REQUIRE(Pbox::buzzerLight(stateOf(screen, "duo"), "single") == BuzzerLight::Off);
    }
    const Pbox::PrintOffer open{.copies = 1, .max_copies = 3, .sent = false};
    const Pbox::PrintOffer sent{.copies = 1, .max_copies = 3, .sent = true};
    REQUIRE(Pbox::buzzerLight(stateOf(GuestScreen::Presentation, "single", open), "single") ==
            BuzzerLight::PrintWindow);
    REQUIRE(Pbox::buzzerLight(stateOf(GuestScreen::Presentation, "single", sent), "single") == BuzzerLight::Off);
    REQUIRE(Pbox::buzzerLight(stateOf(GuestScreen::Presentation, "single"), "single") == BuzzerLight::Idle);
    REQUIRE(Pbox::buzzerLight(stateOf(GuestScreen::Presentation, "duo", open), "single") == BuzzerLight::Idle);
}

TEST_CASE("a buzzer without a session stays dark", "[lights]")
{
    REQUIRE(Pbox::buzzerLight(stateOf(GuestScreen::Idle), "") == BuzzerLight::Off);
}

TEST_CASE("the camera ring runs during the countdown and pulses during the photo", "[lights]")
{
    REQUIRE(Pbox::cameraLight(stateOf(GuestScreen::Countdown, "single")) == CameraLightEffect::Countdown);
    REQUIRE(Pbox::cameraLight(stateOf(GuestScreen::Capturing, "single")) == CameraLightEffect::Capture);
    for (const auto screen : {GuestScreen::Idle,
                              GuestScreen::Presentation,
                              GuestScreen::ShotPreview,
                              GuestScreen::WaitingForPress,
                              GuestScreen::WaitingForCamera,
                              GuestScreen::Processing})
    {
        REQUIRE(Pbox::cameraLight(stateOf(screen, "single")) == CameraLightEffect::Off);
    }
}

TEST_CASE("the driver only sends changes", "[lights]")
{
    Pbox::Testing::TestBuzzer buzzer;
    Pbox::Testing::TestCameraLight ring;
    Pbox::LightDriver driver{{{.buzzer = buzzer, .session_id = "single"}}, &ring};
    for (int i = 0; i < 3; ++i)
    {
        driver.apply(stateOf(GuestScreen::Idle));
    }
    REQUIRE(buzzer.shown == std::vector{BuzzerLight::Idle});
    REQUIRE(ring.shown == std::vector{CameraLightEffect::Off});
    driver.apply(stateOf(GuestScreen::Countdown, "single"));
    REQUIRE(buzzer.shown == std::vector{BuzzerLight::Idle, BuzzerLight::Countdown});
    REQUIRE(ring.shown == std::vector{CameraLightEffect::Off, CameraLightEffect::Countdown});
}

TEST_CASE("a held box shows no start", "[lights]")
{
    auto idle = stateOf(GuestScreen::Idle);
    idle.held = true;
    REQUIRE(Pbox::buzzerLight(idle, "a") == BuzzerLight::Off);
    auto running = stateOf(GuestScreen::Countdown, "a");
    running.held = true;
    REQUIRE(Pbox::buzzerLight(running, "a") == BuzzerLight::Countdown);
}

TEST_CASE("a paused box shows no start", "[lights]")
{
    auto idle = stateOf(GuestScreen::Idle);
    idle.paused = true;
    REQUIRE(Pbox::buzzerLight(idle, "a") == BuzzerLight::Off);
    // A running session still shows what its own buzzer does.
    auto running = stateOf(GuestScreen::Countdown, "a");
    running.paused = true;
    REQUIRE(Pbox::buzzerLight(running, "a") == BuzzerLight::Countdown);
}
