// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Pbox
{
/// The square of a QR code, without its light border.
struct QrCode
{
    int size{0};
    /// size * size entries, row by row. 1 is dark.
    std::vector<std::uint8_t> modules;

    /// Whether the module at column x and row y is dark. Outside the square, everything is light.
    bool dark(int x, int y) const noexcept;
    bool operator==(const QrCode &) const = default;
};

/**
 * Encodes the text as a QR code a phone camera reads.
 *
 * The text goes in as its bytes, so every byte counts, a NUL as well. It uses
 * error correction level Medium, or a higher one when that still fits the
 * same size. Nothing comes back for a text too long for any QR code.
 */
std::optional<QrCode> encodeQr(std::string_view text);

/**
 * The text a phone joins a Wi-Fi with, when it scans it as a QR code.
 *
 * An empty password means an open network. Characters with a meaning in the
 * format are escaped, so any name that is not empty works, and any password.
 */
std::string wifiJoinText(std::string_view ssid, std::string_view password);
} // namespace Pbox
