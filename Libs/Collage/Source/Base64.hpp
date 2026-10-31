// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <span>
#include <string>

namespace Pbox
{
/// Standard base64 with padding, which is what data: URLs expect.
std::string encodeBase64(std::span<const std::byte> data);
} // namespace Pbox
