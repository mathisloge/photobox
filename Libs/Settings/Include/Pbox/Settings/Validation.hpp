// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string_view>
#include <vector>
#include "Settings.hpp"
#include "SettingsProblem.hpp"

namespace Pbox
{
/**
 * Finds the mistakes a hand edit can make that the JSON layer cannot see.
 *
 * Every problem is listed, not only the first one, so they can be fixed in
 * one go. An empty result means the box can run with this event.
 */
std::vector<SettingsProblem> validate(const EventSettings &event);

/// The same for the box settings.
std::vector<SettingsProblem> validate(const BoxSettings &box);

/// Empty, or 4 to 8 digits, so the admin's PIN pad can type every PIN.
bool isValidAdminPin(std::string_view pin);
} // namespace Pbox
