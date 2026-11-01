// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <Pbox/Settings/Settings.hpp>
#include "Pbox/Box/Devices.hpp"

namespace Pbox
{
/**
 * Starts serving the event's photos to phones, as box.json asks for, and sets the Wi-Fi join text.
 *
 * A server that cannot start, for example because its port is taken, is
 * logged, listed and left out, so it never stops the box.
 */
void addPhoneDownload(BuiltDevices &devices, const BoxSettings &box, const std::filesystem::path &event_folder);
} // namespace Pbox
