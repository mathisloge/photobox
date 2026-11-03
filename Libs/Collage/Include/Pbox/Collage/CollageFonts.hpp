// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <filesystem>
#include <string>

namespace Pbox
{
/**
 * Makes a font known to every later collage render.
 *
 * A template names its font with font-family, so the font counts under the
 * family name the file itself carries, in the style the file says it has.
 * The fonts stay known until the program ends, because lunasvg cannot forget one.
 * Safe while another thread renders.
 *
 * @return The family name, or why the file was refused.
 */
std::expected<std::string, std::string> registerCollageFont(const std::filesystem::path &file);
} // namespace Pbox
