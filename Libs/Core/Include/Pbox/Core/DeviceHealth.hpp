// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <functional>

namespace Pbox
{
/// How a device is doing right now, as guests and the admin see it.
enum class DeviceHealth : std::uint8_t
{
    Connecting,
    Ok,
    Error,
};

using HealthObserver = std::move_only_function<void(DeviceHealth)>;
} // namespace Pbox
