// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Storage/PhotoFileName.hpp"
#include <chrono>
#include <cstdlib>
#include <format>
#include <stdexcept>

namespace Pbox
{
namespace
{
// libstdc++ only reads /etc/localtime, so TZ is read here. A systemd unit can
// then set the zone, and the tests can pin it.
const std::chrono::time_zone *localZone()
{
    if (const char *tz = std::getenv("TZ"); tz != nullptr and *tz != '\0')
    {
        try
        {
            return std::chrono::locate_zone(*tz == ':' ? tz + 1 : tz);
        }
        catch (const std::runtime_error &)
        {}
    }
    try
    {
        return std::chrono::current_zone();
    }
    catch (const std::runtime_error &)
    {
        return nullptr;
    }
}

std::string localStamp(std::chrono::system_clock::time_point time)
{
    const auto seconds = std::chrono::floor<std::chrono::seconds>(time);
    if (const auto *zone = localZone())
    {
        return std::format("{:%Y-%m-%d_%H-%M-%S}", std::chrono::zoned_time{zone, seconds}.get_local_time());
    }
    // Without a time zone database the box still names its photos, in UTC.
    return std::format("{:%Y-%m-%d_%H-%M-%S}", seconds);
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
