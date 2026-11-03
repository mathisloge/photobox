// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <string>
#include <Pbox/Core/DeviceHealth.hpp>

namespace Pbox
{
/// What a device on the status page is.
enum class DeviceKind : std::uint8_t
{
    Camera,
    Printer,
    StorageTarget,
    Buzzer,
    CameraLight,
    PhoneDownload,
    /// The event's own folder. Only listed while photos cannot be saved to it.
    LocalFolder,
};

/// One row of the admin's status page.
struct DeviceStatus
{
    /// The device's id from box.json, or its kind's name for one that has none.
    std::string name;
    DeviceKind kind{DeviceKind::Camera};
    DeviceHealth health{DeviceHealth::Connecting};
    /// Such as how many photos wait, or why the device could not be built.
    std::string detail{};
    /// How many photos wait for a storage target.
    std::size_t waiting{0};
    bool operator==(const DeviceStatus &) const = default;
};
} // namespace Pbox
