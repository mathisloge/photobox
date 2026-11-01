// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace Pbox
{
/// How many log lines the admin's log page can show.
inline constexpr std::size_t kRecentLogLines = 500;

/**
 * The newest log lines, newest first, as the console shows them.
 *
 * Every logger from createLogger() writes into this as well. Safe from any
 * thread. A line reaches it once quill's backend has written it, so it may
 * lag a moment behind the call.
 */
std::vector<std::string> recentLogLines();
} // namespace Pbox
