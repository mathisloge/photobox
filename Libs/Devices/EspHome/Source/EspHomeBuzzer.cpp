// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/EspHome/EspHomeBuzzer.hpp"
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <Pbox/Logging/Logger.hpp>
#include "EspHomeClient.hpp"
#include "LightCommand.hpp"

DEFINE_LOGGER(esphome_buzzer);

namespace Pbox
{
namespace
{
// The new name-based form and the form devices used before ESPHome 2026.1.3.
constexpr std::string_view kButton = "binary_sensor/PhotoTriggerButton";
constexpr std::string_view kLegacyButton = "binary_sensor-phototriggerbutton";
constexpr std::string_view kLight = "StatusLight";

std::string_view effectOf(BuzzerLight light)
{
    switch (light)
    {
    case BuzzerLight::Off:
        return {};
    case BuzzerLight::Idle:
        return "IdleMode";
    case BuzzerLight::Countdown:
        return "CountdownMode";
    case BuzzerLight::PrintWindow:
        return "PrintWindow";
    }
    return {};
}
} // namespace

struct EspHomeBuzzer::Impl
{
    explicit Impl(EspHomeOptions options)
        : client{std::move(options),
                 {.connected = [this] { connected(); }, .state = [this](const StateEvent &event) { state(event); }}}
    {}

    void connected()
    {
        // The device sends its current state first, and a release seen only after a reconnect is no press.
        pressed.reset();
        const std::scoped_lock lock{mutex};
        LOG_TRACE_L1(logger_esphome_buzzer(),
                     "Connected, {}",
                     wanted.has_value() ? "sending the wanted light again" : "no light wanted yet");
        if (wanted.has_value())
        {
            client.post(*wanted);
        }
    }

    void state(const StateEvent &event)
    {
        if ((event.id != kButton and event.id != kLegacyButton) or not event.value.has_value())
        {
            return;
        }
        const bool was_pressed = pressed.value_or(false);
        const bool first = not pressed.has_value();
        pressed = *event.value;
        if (first or not was_pressed or *event.value)
        {
            return;
        }
        // The release is the press, so holding the button never starts anything twice.
        const std::scoped_lock lock{observer_mutex};
        if (observer)
        {
            observer();
        }
    }

    // Its own lock, so an observer may ask for a new light while it runs.
    std::mutex observer_mutex;
    PressObserver observer;
    std::mutex mutex;
    std::optional<std::string> wanted;
    // Only touched on the client's thread.
    std::optional<bool> pressed;
    EspHomeClient client;
};

EspHomeBuzzer::EspHomeBuzzer(EspHomeOptions options)
    : impl_{std::make_unique<Impl>(std::move(options))}
{
    impl_->client.start();
}

EspHomeBuzzer::~EspHomeBuzzer() = default;

void EspHomeBuzzer::setPressObserver(PressObserver observer)
{
    const std::scoped_lock lock{impl_->observer_mutex};
    impl_->observer = std::move(observer);
}

void EspHomeBuzzer::setHealthObserver(HealthObserver observer)
{
    impl_->client.setHealthObserver(std::move(observer));
}

void EspHomeBuzzer::show(BuzzerLight light)
{
    auto command = lightCommand(kLight, effectOf(light));
    {
        const std::scoped_lock lock{impl_->mutex};
        impl_->wanted = command;
    }
    LOG_TRACE_L1(logger_esphome_buzzer(), "Asked for {}", command);
    impl_->client.post(std::move(command));
}

ShutdownSender EspHomeBuzzer::shutdown()
{
    return impl_->client.shutdown();
}
} // namespace Pbox
