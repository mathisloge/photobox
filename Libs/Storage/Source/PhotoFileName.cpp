// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Storage/PhotoFileName.hpp"
#include <chrono>
#include <format>
#include <stdexcept>

namespace Pbox
{
namespace
{
std::string localStamp(std::chrono::system_clock::time_point time)
{
    const auto seconds = std::chrono::floor<std::chrono::seconds>(time);
    try
    {
        const std::chrono::zoned_time local{std::chrono::current_zone(), seconds};
        return std::format("{:%Y-%m-%d_%H-%M-%S}", local.get_local_time());
    }
    catch (const std::runtime_error &)
    {
        // Without a time zone database the box still names its photos, in UTC.
        return std::format("{:%Y-%m-%d_%H-%M-%S}", seconds);
    }
}

std::string safe(std::string_view text)
{
    std::string result{text};
    for (auto &c : result)
    {
        const bool allowed =
            (c >= 'a' and c <= 'z') or (c >= 'A' and c <= 'Z') or (c >= '0' and c <= '9') or c == '-' or c == '_';
        if (not allowed)
        {
            c = '-';
        }
    }
    return result;
}
} // namespace

std::string photoFileName(const PhotoName &name)
{
    return std::format("{}_{}_{}.jpg", localStamp(name.started), safe(name.session_id), safe(name.part));
}
} // namespace Pbox
