// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Base64.hpp"
#include <cstdint>
#include <string_view>

namespace Pbox
{
std::string encodeBase64(std::span<const std::byte> data)
{
    constexpr std::string_view kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve((data.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < data.size(); i += 3)
    {
        const std::size_t left = data.size() - i;
        std::uint32_t chunk = std::to_integer<std::uint32_t>(data[i]) << 16U;
        if (left > 1)
        {
            chunk |= std::to_integer<std::uint32_t>(data[i + 1]) << 8U;
        }
        if (left > 2)
        {
            chunk |= std::to_integer<std::uint32_t>(data[i + 2]);
        }
        result += kAlphabet[(chunk >> 18U) & 0x3FU];
        result += kAlphabet[(chunk >> 12U) & 0x3FU];
        result += left > 1 ? kAlphabet[(chunk >> 6U) & 0x3FU] : '=';
        result += left > 2 ? kAlphabet[chunk & 0x3FU] : '=';
    }
    return result;
}
} // namespace Pbox
