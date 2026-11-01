// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TestBuzzer.hpp"
#include <utility>

namespace Pbox::Testing
{
void TestBuzzer::setPressObserver(PressObserver observer)
{
    press_observer_ = std::move(observer);
}

void TestBuzzer::setHealthObserver(HealthObserver observer)
{
    health_observer_ = std::move(observer);
    if (health_observer_)
    {
        health_observer_(health_);
    }
}

void TestBuzzer::show(BuzzerLight light)
{
    shown.push_back(light);
}

ShutdownSender TestBuzzer::shutdown()
{
    return stdexec::just();
}

void TestBuzzer::press()
{
    if (press_observer_)
    {
        press_observer_();
    }
}

void TestBuzzer::setHealth(DeviceHealth health)
{
    if (std::exchange(health_, health) != health and health_observer_)
    {
        health_observer_(health_);
    }
}

void TestCameraLight::setHealthObserver(HealthObserver observer)
{
    health_observer_ = std::move(observer);
    if (health_observer_)
    {
        health_observer_(DeviceHealth::Ok);
    }
}

void TestCameraLight::show(CameraLightEffect effect)
{
    shown.push_back(effect);
}

ShutdownSender TestCameraLight::shutdown()
{
    return stdexec::just();
}
} // namespace Pbox::Testing
