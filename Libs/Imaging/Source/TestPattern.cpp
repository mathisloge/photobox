// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Imaging/TestPattern.hpp"
#include <algorithm>

namespace Pbox
{
void drawTestPattern(std::span<std::uint8_t> rgba, Size size, std::uint32_t seed)
{
    const auto expected = static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * 4;
    if (rgba.size() < expected)
    {
        throw ImagingError{"The buffer is too small for the test pattern"};
    }
    auto *out = rgba.data();
    const int width = std::max(size.width, 1);
    const int height = std::max(size.height, 1);
    for (int y = 0; y < size.height; ++y)
    {
        for (int x = 0; x < size.width; ++x)
        {
            *out++ = static_cast<std::uint8_t>((x * 255 / width + seed * 7) & 0xFFU);
            *out++ = static_cast<std::uint8_t>((y * 255 / height + seed * 3) & 0xFFU);
            *out++ = static_cast<std::uint8_t>(((x + y) / 4 + seed * 11) & 0xFFU);
            *out++ = 0xFF;
        }
    }
}

PixelBuffer makeTestPattern(Size size, std::uint32_t seed)
{
    PixelBuffer pixels{size};
    drawTestPattern(pixels.rgba(), size, seed);
    return pixels;
}
} // namespace Pbox
