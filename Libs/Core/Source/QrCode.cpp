// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Core/QrCode.hpp"
#include <algorithm>
#include <array>
#include <qrcodegen.h>

namespace Pbox
{
namespace
{
// These characters have a meaning in the Wi-Fi format, so they are written with a backslash.
// Values are never put in quotes. Current phones would keep the quotes as part of the name.
std::string escapeWifi(std::string_view text)
{
    std::string escaped;
    escaped.reserve(text.size());
    for (const char c : text)
    {
        if (c == '\\' or c == ';' or c == ',' or c == ':' or c == '"')
        {
            escaped += '\\';
        }
        escaped += c;
    }
    return escaped;
}
} // namespace

bool QrCode::dark(int x, int y) const noexcept
{
    if (x < 0 or y < 0 or x >= size or y >= size)
    {
        return false;
    }
    return modules[static_cast<std::size_t>(y * size + x)] != 0;
}

std::optional<QrCode> encodeQr(std::string_view text)
{
    // The bytes go in as they are, so a NUL inside the text cannot end it early.
    std::array<std::uint8_t, qrcodegen_BUFFER_LEN_MAX> data{};
    if (text.size() > data.size())
    {
        return std::nullopt;
    }
    std::ranges::transform(text, data.begin(), [](char c) { return static_cast<std::uint8_t>(c); });
    std::array<std::uint8_t, qrcodegen_BUFFER_LEN_MAX> code{};
    if (not qrcodegen_encodeBinary(data.data(),
                                   text.size(),
                                   code.data(),
                                   qrcodegen_Ecc_MEDIUM,
                                   qrcodegen_VERSION_MIN,
                                   qrcodegen_VERSION_MAX,
                                   qrcodegen_Mask_AUTO,
                                   true))
    {
        return std::nullopt;
    }
    QrCode qr;
    qr.size = qrcodegen_getSize(code.data());
    qr.modules.reserve(static_cast<std::size_t>(qr.size * qr.size));
    for (int y = 0; y < qr.size; ++y)
    {
        for (int x = 0; x < qr.size; ++x)
        {
            qr.modules.push_back(qrcodegen_getModule(code.data(), x, y) ? 1 : 0);
        }
    }
    return qr;
}

std::string wifiJoinText(std::string_view ssid, std::string_view password)
{
    if (password.empty())
    {
        return "WIFI:T:nopass;S:" + escapeWifi(ssid) + ";;";
    }
    return "WIFI:T:WPA;S:" + escapeWifi(ssid) + ";P:" + escapeWifi(password) + ";;";
}
} // namespace Pbox
