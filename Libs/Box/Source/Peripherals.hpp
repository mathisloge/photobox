// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <vector>
#include <Pbox/Settings/Settings.hpp>
#include "Pbox/Box/Devices.hpp"

namespace Pbox
{
/**
 * Builds the ESPHome devices box.json lists, each by its kind, into the devices.
 *
 * A device that cannot be built, for example because of an address it cannot
 * use, is left out, logged and listed, so it never stops the box. Only the
 * first camera light is used.
 */
void addPeripherals(BuiltDevices &devices, const std::vector<EspHomeSettings> &settings);
} // namespace Pbox
