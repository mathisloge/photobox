// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <vector>
#include <Pbox/Core/Buzzer.hpp>
#include <Pbox/Core/CameraLight.hpp>

namespace Pbox::Testing
{
/**
 * A buzzer the test presses by hand. It records every light it was asked to show.
 *
 * Presses and observers are only handled on the test's thread, so it needs no lock.
 */
class TestBuzzer final : public Buzzer
{
  public:
    void setPressObserver(PressObserver observer) override;
    void setHealthObserver(HealthObserver observer) override;
    void show(BuzzerLight light) override;
    /// Nothing runs in the background, so there is nothing to wait for.
    ShutdownSender shutdown() override;

    /// A guest presses and releases the button.
    void press();
    void setHealth(DeviceHealth health);

    std::vector<BuzzerLight> shown;

  private:
    PressObserver press_observer_;
    HealthObserver health_observer_;
    DeviceHealth health_{DeviceHealth::Ok};
};

/// A camera light that records every effect it was asked to show.
class TestCameraLight final : public CameraLight
{
  public:
    void setHealthObserver(HealthObserver observer) override;
    void show(CameraLightEffect effect) override;
    ShutdownSender shutdown() override;

    std::vector<CameraLightEffect> shown;

  private:
    HealthObserver health_observer_;
};
} // namespace Pbox::Testing
