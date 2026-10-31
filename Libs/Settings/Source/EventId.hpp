// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Pbox
{
/**
 * A folder name for a new event, such as "2026-11-14-anna-und-ben".
 *
 * It only uses lower-case ASCII letters, digits and dashes, so it is safe on
 * every file system and can never point outside the events folder. Names in
 * any script are spelled out in Latin letters, with German umlauts as "ae",
 * "oe" and "ue". A name already taken gets a number appended.
 */
std::string eventIdFor(std::string_view name,
                       std::optional<std::chrono::year_month_day> date,
                       const std::function<bool(std::string_view)> &taken);

/// False for names that are empty or could point outside the events folder.
bool isEventId(std::string_view id);
} // namespace Pbox
