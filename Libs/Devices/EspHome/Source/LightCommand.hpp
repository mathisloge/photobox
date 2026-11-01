// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <format>
#include <string>
#include <string_view>
#include <Pbox/Net/Url.hpp>

namespace Pbox
{
/// The web server's path for an effect, or for turning the light off when the effect is empty.
inline std::string lightCommand(std::string_view light, std::string_view effect)
{
    if (effect.empty())
    {
        return std::format("/light/{}/turn_off", encodeSegment(light));
    }
    return std::format("/light/{}/turn_on?effect={}", encodeSegment(light), encodeSegment(effect));
}
} // namespace Pbox
