// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Core/Lights.hpp"

namespace Pbox
{
namespace
{
BuzzerLight presenting(const GuestState &state, bool own)
{
    // Another session's result makes way for this buzzer's session.
    if (not own)
    {
        return BuzzerLight::Idle;
    }
    const auto &print = state.session.print;
    if (not print.has_value())
    {
        // Without an offer a press starts the session anew.
        return BuzzerLight::Idle;
    }
    if (print->sent)
    {
        // A press is taken and ignored once the copies went out.
        return BuzzerLight::Off;
    }
    return BuzzerLight::PrintWindow;
}

BuzzerLight lightFor(const GuestState &state, std::string_view session_id)
{
    const bool own = state.active_session == session_id;
    switch (state.screen)
    {
    case GuestScreen::Idle:
        return BuzzerLight::Idle;
    case GuestScreen::Presentation:
        return presenting(state, own);
    case GuestScreen::Countdown:
    case GuestScreen::Capturing:
    case GuestScreen::ShotPreview:
    case GuestScreen::WaitingForPress:
    case GuestScreen::WaitingForCamera:
    case GuestScreen::Processing:
        break;
    }
    // While a session is busy, only its own buzzer shows that it runs.
    if (own)
    {
        return BuzzerLight::Countdown;
    }
    return BuzzerLight::Off;
}
} // namespace

BuzzerLight buzzerLight(const GuestState &state, std::string_view session_id)
{
    if (session_id.empty() or state.camera_health != DeviceHealth::Ok)
    {
        return BuzzerLight::Off;
    }
    const auto light = lightFor(state, session_id);
    // While the box changes its devices or the admin works nothing starts, so a light that invites a start goes out.
    if ((state.paused or state.held) and light == BuzzerLight::Idle)
    {
        return BuzzerLight::Off;
    }
    return light;
}

CameraLightEffect cameraLight(const GuestState &state)
{
    switch (state.screen)
    {
    case GuestScreen::Countdown:
        return CameraLightEffect::Countdown;
    case GuestScreen::Capturing:
        return CameraLightEffect::Capture;
    case GuestScreen::Idle:
    case GuestScreen::Presentation:
    case GuestScreen::WaitingForCamera:
    case GuestScreen::ShotPreview:
    case GuestScreen::WaitingForPress:
    case GuestScreen::Processing:
        return CameraLightEffect::Off;
    }
    return CameraLightEffect::Off;
}

LightDriver::LightDriver(std::vector<BuzzerLink> buzzers, CameraLight *camera_light)
    : camera_light_{camera_light}
{
    for (auto &link : buzzers)
    {
        buzzers_.push_back({.link = std::move(link), .shown = std::nullopt});
    }
}

void LightDriver::apply(const GuestState &state)
{
    for (auto &buzzer : buzzers_)
    {
        const auto light = buzzerLight(state, buzzer.link.session_id);
        if (buzzer.shown != light)
        {
            buzzer.shown = light;
            buzzer.link.buzzer.show(light);
        }
    }
    if (camera_light_ != nullptr)
    {
        const auto effect = cameraLight(state);
        if (camera_shown_ != effect)
        {
            camera_shown_ = effect;
            camera_light_->show(effect);
        }
    }
}
} // namespace Pbox
