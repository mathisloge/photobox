// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "Buzzer.hpp"
#include "CameraLight.hpp"
#include "GuestState.hpp"

namespace Pbox
{
/**
 * The light of the buzzer that starts the given session.
 *
 * It tells guests what a press of that buzzer does right now, so it follows
 * the same rules as Photobox::trigger(). An empty session id means no session
 * lists the buzzer, so a press never does anything. While the box is paused
 * or held for the admin, a buzzer that could only start a session stays dark.
 */
BuzzerLight buzzerLight(const GuestState &state, std::string_view session_id);

/// The light ring runs during the countdown and pulses during the photo, so guests look at the lens.
CameraLightEffect cameraLight(const GuestState &state);

/// A buzzer and the session it starts.
struct BuzzerLink
{
    Buzzer &buzzer;
    std::string session_id;
};

/**
 * Keeps every light in line with what guests see.
 *
 * It is fed each new state on the core and only sends changes, because every
 * effect is a request to a small device on the network.
 */
class LightDriver
{
  public:
    /**
     * @param buzzers The buzzers to light, each with the session it starts.
     * @param camera_light The light ring, or null for a box without one.
     */
    LightDriver(std::vector<BuzzerLink> buzzers, CameraLight *camera_light);

    /// Shows what the new state means on every light whose effect changed. The first call lights them all.
    void apply(const GuestState &state);

  private:
    struct LitBuzzer
    {
        BuzzerLink link;
        std::optional<BuzzerLight> shown;
    };

    std::vector<LitBuzzer> buzzers_;
    CameraLight *camera_light_;
    std::optional<CameraLightEffect> camera_shown_;
};
} // namespace Pbox
