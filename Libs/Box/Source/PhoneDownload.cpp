// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PhoneDownload.hpp"
#include <exception>
#include <Pbox/Core/QrCode.hpp>
#include <Pbox/Devices/Download/DownloadServer.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(phone);

namespace Pbox
{
void addPhoneDownload(BuiltDevices &devices, const BoxSettings &box, const std::filesystem::path &event_folder)
{
    if (box.wifi.has_value())
    {
        devices.wifi_join = wifiJoinText(box.wifi->ssid, box.wifi->password);
    }
    if (not box.phone_download.has_value())
    {
        return;
    }
    try
    {
        devices.share = std::make_unique<DownloadServer>(
            DownloadServerOptions{.event_folder = event_folder,
                                  .address = box.phone_download->address,
                                  .port = static_cast<unsigned short>(box.phone_download->port)});
    }
    catch (const std::exception &error)
    {
        LOG_WARNING(logger_phone(), "Phone download is off: {}", error.what());
        devices.left_out.push_back({.name = "phone_download",
                                    .kind = DeviceKind::PhoneDownload,
                                    .health = DeviceHealth::Error,
                                    .detail = error.what()});
    }
}
} // namespace Pbox
