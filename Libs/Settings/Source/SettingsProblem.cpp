// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Settings/SettingsProblem.hpp"
#include <format>

namespace Pbox
{
std::string describe(const SettingsProblem &problem)
{
    std::string text;
    const auto add = [&](std::string_view part) {
        if (not text.empty())
        {
            text += ": ";
        }
        text += part;
    };
    if (not problem.file.empty())
    {
        add(problem.file.string());
    }
    if (problem.line.has_value())
    {
        add(std::format("line {}", *problem.line));
    }
    if (not problem.field.empty())
    {
        add(problem.field);
    }
    add(problem.message);
    return text;
}
} // namespace Pbox
