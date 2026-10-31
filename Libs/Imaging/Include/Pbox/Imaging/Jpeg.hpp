// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <optional>
#include <span>
#include "FramePool.hpp"
#include "Image.hpp"

namespace Pbox
{
/// Reads only the header, so it is cheap even for large photos. Throws ImagingError.
Size readJpegSize(std::span<const std::byte> jpeg);

/**
 * Decodes a JPEG no larger than needed to cover the target size.
 *
 * Camera photos are far bigger than any screen. Decoding with the JPEG's own
 * scaling keeps memory low on small boards. The result is at least the
 * target size in both directions unless the photo itself is smaller. It is
 * never upscaled. Throws ImagingError.
 */
PixelBuffer decodeJpegScaled(std::span<const std::byte> jpeg, Size target);

/**
 * Decodes a live view JPEG straight into a pool frame, so streaming allocates nothing.
 *
 * It picks the smallest scaling that covers the target and still fits the
 * pool. If nothing covers the target, the largest size that fits wins.
 * Returns nothing when the pool has no free frame. Throws ImagingError for bad
 * data or when even the smallest scaling does not fit the pool.
 */
std::optional<PooledFrame> decodeJpegInto(std::span<const std::byte> jpeg, Size target, FramePool &pool);

/// Throws ImagingError if the view does not hold width * height * 4 bytes.
EncodedImage encodeJpeg(ImageView pixels, int quality = 90);
} // namespace Pbox
