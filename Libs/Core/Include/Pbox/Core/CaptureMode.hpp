// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>

namespace Pbox
{
/// How a collage moves from one photo to the next.
enum class CaptureMode : std::uint8_t
{
    /// The next countdown starts on its own.
    Automatic,
    /// The box waits for a press or a tap before each photo.
    Manual,
};
} // namespace Pbox
