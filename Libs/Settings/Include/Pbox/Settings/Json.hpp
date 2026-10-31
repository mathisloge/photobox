// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <string>
#include <string_view>
#include "Settings.hpp"
#include "SettingsProblem.hpp"

/**
 * @file
 * Reading and writing the settings files.
 *
 * Missing fields keep their defaults, so files written by an older version
 * still load. Unknown fields are errors, so a typo is never ignored.
 */

namespace Pbox
{
std::expected<BoxSettings, SettingsProblem> parseBoxSettings(std::string_view json);
std::expected<EventSettings, SettingsProblem> parseEventSettings(std::string_view json);

/// Indented, so people can read and edit the file.
std::string toJson(const BoxSettings &settings);
/// Indented, so people can read and edit the file.
std::string toJson(const EventSettings &settings);
} // namespace Pbox
