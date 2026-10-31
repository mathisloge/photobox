// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <span>
#include "Image.hpp"

namespace Pbox
{
/**
 * Draws a colourful gradient for fake cameras and tests.
 *
 * The same seed always gives the same pixels. Changing the seed shifts the
 * pattern, which makes a fake live view visibly move.
 */
void drawTestPattern(std::span<std::uint8_t> rgba, Size size, std::uint32_t seed);

PixelBuffer makeTestPattern(Size size, std::uint32_t seed);
} // namespace Pbox
