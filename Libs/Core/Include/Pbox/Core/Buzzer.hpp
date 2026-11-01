// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <functional>
#include "DeviceHealth.hpp"
#include "DeviceSenders.hpp"

namespace Pbox
{
/// What a buzzer's light tells guests about a press right now.
enum class BuzzerLight : std::uint8_t
{
    /// A press does nothing.
    Off,
    /// A press starts this buzzer's session.
    Idle,
    /// This buzzer's session is taking photos.
    Countdown,
    /// A press adds a copy.
    PrintWindow,
};

using PressObserver = std::move_only_function<void()>;

/**
 * A button guests press, with a light around it.
 *
 * Device libraries implement it. A buzzer that is offline must never block
 * the caller, because the box keeps running without it.
 */
class Buzzer
{
  public:
    Buzzer() = default;
    Buzzer(const Buzzer &) = delete;
    Buzzer &operator=(const Buzzer &) = delete;
    Buzzer(Buzzer &&) = delete;
    Buzzer &operator=(Buzzer &&) = delete;
    virtual ~Buzzer() = default;

    /**
     * The observer is called on any thread, once per press.
     *
     * Thread-safe. An empty observer stops the presses. Once that call
     * returns, no press is running and none follows. The observer must not
     * set a new observer on its own buzzer.
     */
    virtual void setPressObserver(PressObserver observer) = 0;
    /// Follows the rules of Camera::setHealthObserver().
    virtual void setHealthObserver(HealthObserver observer) = 0;
    /// Thread-safe. The newest call wins, so a buzzer that is slow to answer never falls behind.
    virtual void show(BuzzerLight light) = 0;
    /**
     * Must complete before the buzzer is destroyed. No other call is allowed afterwards.
     *
     * The stop is asked for as soon as this is called, so several devices can stop together.
     */
    virtual ShutdownSender shutdown() = 0;
};
} // namespace Pbox
