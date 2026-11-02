// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/Devices.hpp"
#include <exception>
#include <Pbox/Devices/Cups/CupsPrinter.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Net/Url.hpp>
#include <Pbox/Storage/EventStorage.hpp>
#include "Peripherals.hpp"
#include "PhoneDownload.hpp"
#include "StorageTargets.hpp"

DEFINE_LOGGER(devices);

namespace Pbox
{
ServiceDevices BuiltDevices::services(const std::map<std::string, std::string> &buzzer_sessions) const
{
    ServiceDevices services{
        .printer = printer.get(), .storage = storage.get(), .share = share.get(), .camera_light = camera_light.get()};
    for (const auto &[id, buzzer] : buzzers)
    {
        // A buzzer that no session lists stays linked to none, so it stays dark.
        const auto session = buzzer_sessions.find(id);
        std::string session_id;
        if (session != buzzer_sessions.end())
        {
            session_id = session->second;
        }
        services.buzzers.push_back({.buzzer = *buzzer, .session_id = std::move(session_id)});
    }
    return services;
}

BuiltDevices buildDevices(const DeviceContext &context)
{
    BuiltDevices devices;
    if (const auto &printer = context.box.printer)
    {
        LOG_INFO(logger_devices(), "Printing to {}", withoutUserInfo(printer->destination));
        devices.printer = std::make_unique<CupsPrinter>(
            context.printer_thread,
            CupsPrinterOptions{.destination = printer->destination, .options = printer->options});
    }
    devices.storage =
        std::make_unique<EventStorage>(context.storage_thread,
                                       EventStorageOptions{.event_folder = context.event_folder,
                                                           .event_id = context.event_id,
                                                           .forget_targets = context.forget_targets},
                                       makeStorageTargets(context.box.storage, context.data_folder, devices.left_out));
    addPhoneDownload(devices, context.box, context.event_folder);
    addPeripherals(devices, context.box.esphome);
    return devices;
}

exec::task<void> shutDownDevices(BuiltDevices devices)
{
    // A press must not reach a box that no longer uses these, so the buzzers are cut off first.
    for (auto &[id, buzzer] : devices.buzzers)
    {
        buzzer->setPressObserver({});
    }
    std::vector<ShutdownSender> stopping;
    if (devices.printer != nullptr)
    {
        stopping.push_back(devices.printer->shutdown());
    }
    if (devices.storage != nullptr)
    {
        stopping.push_back(devices.storage->shutdown());
    }
    if (devices.share != nullptr)
    {
        stopping.push_back(devices.share->shutdown());
    }
    for (auto &[id, buzzer] : devices.buzzers)
    {
        stopping.push_back(buzzer->shutdown());
    }
    if (devices.camera_light != nullptr)
    {
        stopping.push_back(devices.camera_light->shutdown());
    }
    for (auto &device : stopping)
    {
        co_await std::move(device);
    }
}
} // namespace Pbox
