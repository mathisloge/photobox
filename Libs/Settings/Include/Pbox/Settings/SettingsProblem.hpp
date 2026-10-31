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
    /// Set for a broken file when the parser knows where it broke.
    std::optional<int> line;
    /// The path of a wrong value, such as "sessions[1].color". Empty for a broken file.
    std::string field;
    /// What is wrong, written for the person fixing the file.
    std::string message;
    bool operator==(const SettingsProblem &) const = default;
};

/// One line for the log and the admin, for example "box.json: line 4: ...".
std::string describe(const SettingsProblem &problem);
} // namespace Pbox
