// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Peripherals.hpp"
#include <algorithm>
#include <array>
#include <exception>
#include <Pbox/Devices/EspHome/EspHomeBuzzer.hpp>
#include <Pbox/Devices/EspHome/EspHomeCameraLight.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(peripherals);

namespace Pbox
{
namespace
{
void buzzer(BuiltDevices &peripherals, const EspHomeSettings &settings)
{
    // A running device must never be dropped without its shutdown, so nothing that can throw comes between building and
    // storing it.
    auto id = settings.id;
    auto device = std::make_unique<EspHomeBuzzer>(EspHomeOptions{.url = settings.url});
    peripherals.buzzers.emplace_back(std::move(id), std::move(device));
    LOG_INFO(logger_peripherals(), "Buzzer {} at {}", settings.id, settings.url);
}

void cameraLight(BuiltDevices &peripherals, const EspHomeSettings &settings)
{
    if (peripherals.camera_light != nullptr)
    {
        LOG_WARNING(logger_peripherals(), "Settings: only one camera light is used, so {} is left out", settings.id);
        peripherals.left_out.push_back({.name = settings.id,
                                        .kind = DeviceKind::CameraLight,
                                        .health = DeviceHealth::Error,
                                        .detail = "only one camera light is used"});
        return;
    }
    peripherals.camera_light = std::make_unique<EspHomeCameraLight>(EspHomeOptions{.url = settings.url});
    peripherals.camera_light_id = settings.id;
    LOG_INFO(logger_peripherals(), "Camera light {} at {}", settings.id, settings.url);
}

struct PeripheralKind
{
    EspHomeKind kind;
    void (*build)(BuiltDevices &peripherals, const EspHomeSettings &settings);
};

// A new kind of device adds its settings and one function here.
constexpr std::array kDeviceKinds{PeripheralKind{EspHomeKind::Buzzer, &buzzer},
                                  PeripheralKind{EspHomeKind::CameraLight, &cameraLight}};
} // namespace

void addPeripherals(BuiltDevices &peripherals, const std::vector<EspHomeSettings> &settings)
{
    // With room for every device, adding a buzzer never throws.
    peripherals.buzzers.reserve(settings.size());
    for (const auto &entry : settings)
    {
        const auto kind = std::ranges::find(kDeviceKinds, entry.kind, &PeripheralKind::kind);
        if (kind == kDeviceKinds.end())
        {
            LOG_WARNING(logger_peripherals(), "Settings: the device {} has a kind the box cannot build", entry.id);
            continue;
        }
        try
        {
            kind->build(peripherals, entry);
        }
        catch (const std::exception &error)
        {
            LOG_WARNING(logger_peripherals(), "Settings: the device {} is left out: {}", entry.id, error.what());
            peripherals.left_out.push_back(
                {.name = entry.id,
                 .kind = entry.kind == EspHomeKind::CameraLight ? DeviceKind::CameraLight : DeviceKind::Buzzer,
                 .health = DeviceHealth::Error,
                 .detail = error.what()});
        }
    }
}
} // namespace Pbox
