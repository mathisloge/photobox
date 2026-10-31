// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace Pbox
{
/**
 * Something wrong in a settings file, precise enough to fix it by hand.
 *
 * A broken file names the line. A wrong value names the field path, such as
 * "sessions[1].color".
 */
struct SettingsProblem
{
    /// Relative to the settings folder. Empty until the store knows the file.
    std::filesystem::path file;
    std::optional<int> line;
    std::string field;
    std::string message;
    bool operator==(const SettingsProblem &) const = default;
};

/// One line for the log and the admin, for example "box.json: line 4: ...".
std::string describe(const SettingsProblem &problem);
} // namespace Pbox
