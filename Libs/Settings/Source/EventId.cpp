// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EventId.hpp"
#include <array>
#include <format>
#include <utility>

namespace Pbox
{
namespace
{
// The second UTF-8 byte of the German letters after 0xC3, and how they are spelled out.
constexpr std::array<std::pair<unsigned char, std::string_view>, 7> kSpelledOut{{
    {0xA4, "ae"}, // ä
    {0xB6, "oe"}, // ö
    {0xBC, "ue"}, // ü
    {0x84, "ae"}, // Ä
    {0x96, "oe"}, // Ö
    {0x9C, "ue"}, // Ü
    {0x9F, "ss"}, // ß
}};

std::string slug(std::string_view name)
{
    std::string result;
    bool pending_dash{false};
    const auto append = [&](std::string_view text) {
        if (pending_dash and not result.empty())
        {
            result += '-';
        }
        pending_dash = false;
        result += text;
    };
    for (std::size_t i = 0; i < name.size(); ++i)
    {
        const auto byte = static_cast<unsigned char>(name[i]);
        if ((byte >= 'a' and byte <= 'z') or (byte >= '0' and byte <= '9'))
        {
            append(std::string_view{&name[i], 1});
        }
        else if (byte >= 'A' and byte <= 'Z')
        {
            const char lower = static_cast<char>(byte - 'A' + 'a');
            append(std::string_view{&lower, 1});
        }
        else if (byte == 0xC3 and i + 1 < name.size())
        {
            const auto next = static_cast<unsigned char>(name[i + 1]);
            const auto *const spelled =
                std::ranges::find(kSpelledOut, next, &std::pair<unsigned char, std::string_view>::first);
            if (spelled != kSpelledOut.end())
            {
                append(spelled->second);
                ++i;
                continue;
            }
            pending_dash = true;
        }
        else
        {
            pending_dash = true;
        }
    }
    return result;
}
} // namespace

std::string eventIdFor(std::string_view name,
                       std::optional<std::chrono::year_month_day> date,
                       const std::function<bool(std::string_view)> &taken)
{
    auto base = slug(name);
    if (base.empty())
    {
        base = "event";
    }
    if (date.has_value())
    {
        base = std::format("{:%F}-{}", *date, base);
    }
    if (not taken(base))
    {
        return base;
    }
    for (int number = 2;; ++number)
    {
        auto candidate = std::format("{}-{}", base, number);
        if (not taken(candidate))
        {
            return candidate;
        }
    }
}

bool isEventId(std::string_view id)
{
    return not id.empty() and id != "." and id != ".." and not id.contains('/') and not id.contains('\0');
}
} // namespace Pbox
