// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include "DeviceHealth.hpp"
#include "DeviceSenders.hpp"

namespace Pbox
{
/// What the light ring around the lens shows, so guests look at the camera.
enum class CameraLightEffect : std::uint8_t
{
    Off,
    /// A light runs around the ring while the countdown runs.
    Countdown,
    /// The ring pulses fast until the photo is taken.
    Capture,
};

/// The light ring around the camera lens. The same rules as for a Buzzer apply.
class CameraLight
{
  public:
    CameraLight() = default;
    CameraLight(const CameraLight &) = delete;
    CameraLight &operator=(const CameraLight &) = delete;
    CameraLight(CameraLight &&) = delete;
    CameraLight &operator=(CameraLight &&) = delete;
    virtual ~CameraLight() = default;

    /// Follows the rules of Camera::setHealthObserver().
    virtual void setHealthObserver(HealthObserver observer) = 0;
    /// Thread-safe. The newest call wins.
    virtual void show(CameraLightEffect effect) = 0;
    /// Must complete before the ring is destroyed, and stops as a Buzzer does. No other call is allowed afterwards.
    virtual ShutdownSender shutdown() = 0;
};
} // namespace Pbox
