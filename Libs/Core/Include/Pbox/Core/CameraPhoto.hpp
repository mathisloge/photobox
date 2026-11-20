// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <optional>
#include <string>
#include <Pbox/Imaging/Image.hpp>

namespace Pbox
{
/// The RAW a camera saved next to its JPEG, kept for later editing.
struct RawPhoto
{
    EncodedImage bytes;
    /// The camera's own extension without the dot, as the camera wrote it, such as "CR3".
    std::string extension;
};

/// What one capture brings back. The JPEG is always there. The RAW only when the camera is set to RAW+JPEG.
struct CameraPhoto
{
    EncodedImage jpeg;
    std::optional<RawPhoto> raw;
};
} // namespace Pbox
