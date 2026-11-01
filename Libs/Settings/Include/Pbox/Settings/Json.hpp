// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <optional>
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
/**
 * Reads box settings. Fields that are not in the text keep their defaults.
 *
 * @returns the first problem found: a broken file with its line where known,
 * or a wrong or unknown field with its path.
 */
std::expected<BoxSettings, SettingsProblem> parseBoxSettings(std::string_view json);
/**
 * Reads only the admin PIN of a box.json that parseBoxSettings() refuses, for example for an unknown key.
 *
 * @returns an empty PIN when the object has none, and nothing when the text is
 * no JSON object or the PIN is not a string.
 */
std::optional<std::string> adminPinOf(std::string_view json);
/// Reads event settings the same way as parseBoxSettings().
std::expected<EventSettings, SettingsProblem> parseEventSettings(std::string_view json);

/// Indented, so people can read and edit the file.
std::string toJson(const BoxSettings &settings);
/// Indented, so people can read and edit the file.
std::string toJson(const EventSettings &settings);
} // namespace Pbox
