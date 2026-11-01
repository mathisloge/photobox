// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/EspHome/EspHomeCameraLight.hpp"
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include "EspHomeClient.hpp"
#include "LightCommand.hpp"

namespace Pbox
{
namespace
{
constexpr std::string_view kLight = "CameraLensLight";

std::string_view effectOf(CameraLightEffect effect)
{
    switch (effect)
    {
    case CameraLightEffect::Off:
        return {};
    case CameraLightEffect::Countdown:
        return "Countdown";
    case CameraLightEffect::Capture:
        return "Capture";
    }
    return {};
}
} // namespace

struct EspHomeCameraLight::Impl
{
    explicit Impl(EspHomeOptions options)
        : client{std::move(options), {.connected = [this] { connected(); }, .state = {}}}
    {}

    void connected()
    {
        // The ring may have restarted, so it gets the effect it should show again.
        const std::scoped_lock lock{mutex};
        if (wanted.has_value())
        {
            client.post(*wanted);
        }
    }

    std::mutex mutex;
    std::optional<std::string> wanted;
    EspHomeClient client;
};

EspHomeCameraLight::EspHomeCameraLight(EspHomeOptions options)
    : impl_{std::make_unique<Impl>(std::move(options))}
{
    impl_->client.start();
}

EspHomeCameraLight::~EspHomeCameraLight() = default;

void EspHomeCameraLight::setHealthObserver(HealthObserver observer)
{
    impl_->client.setHealthObserver(std::move(observer));
}

void EspHomeCameraLight::show(CameraLightEffect effect)
{
    auto command = lightCommand(kLight, effectOf(effect));
    {
        const std::scoped_lock lock{impl_->mutex};
        impl_->wanted = command;
    }
    impl_->client.post(std::move(command));
}

ShutdownSender EspHomeCameraLight::shutdown()
{
    return impl_->client.shutdown();
}
} // namespace Pbox
