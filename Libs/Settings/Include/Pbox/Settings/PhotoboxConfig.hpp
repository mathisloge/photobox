// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Settings/Settings.hpp>

namespace Pbox
{
/// The sessions and timings of an event, as the core runs them. The preview size comes from the screen.
PhotoboxConfig toPhotoboxConfig(const EventSettings &event, Size preview_size);
} // namespace Pbox
