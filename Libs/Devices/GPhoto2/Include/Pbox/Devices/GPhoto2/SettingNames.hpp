// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <span>
#include <string_view>

namespace Pbox::GPhoto2
{
/**
 * The gphoto2 names a curated setting may have, in priority order.
 *
 * Canon and Nikon name some settings differently, for example aperture and
 * f-number. The first name a camera knows wins. Unknown ids have none.
 */
std::span<const std::string_view> namesFor(std::string_view setting_id);
} // namespace Pbox::GPhoto2
