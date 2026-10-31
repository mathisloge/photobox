// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <Pbox/Core/Photobox.hpp>
#include "Settings.hpp"

namespace Pbox
{
/// The part of an event the core runs sessions with. The preview size comes from the screen, not the event.
PhotoboxConfig toPhotoboxConfig(const EventSettings &event, Size preview_size);
} // namespace Pbox
