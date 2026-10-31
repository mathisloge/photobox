// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>

namespace Pbox
{
/// Whether a finished session offers prints.
enum class PrintMode : std::uint8_t
{
    Off,
    /// Guests ask for copies by tapping or pressing again.
    OnRequest,
    /// One copy is counted right away, and guests may add more.
    Always,
};
} // namespace Pbox
