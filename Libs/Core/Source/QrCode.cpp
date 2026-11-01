// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Core/QrCode.hpp"
#include <array>
#include <qrcodegen/qrcodegen.h>

namespace Pbox
{
namespace
{
// These characters have a meaning in the Wi-Fi format, so they are written with a backslash.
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
    return modules[static_cast<std::size_t>(y * size + x)] != 0;
}

std::optional<QrCode> encodeQr(std::string_view text)
{
    // The library reads a C string, so the text needs its own terminated copy.
    const std::string terminated{text};
    std::array<std::uint8_t, qrcodegen_BUFFER_LEN_MAX> code{};
    std::array<std::uint8_t, qrcodegen_BUFFER_LEN_MAX> scratch{};
    if (not qrcodegen_encodeText(terminated.c_str(),
                                 scratch.data(),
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
