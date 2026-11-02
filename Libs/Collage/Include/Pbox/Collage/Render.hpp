// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <span>
#include <string>
#include <Pbox/Imaging/Image.hpp>
#include "CollageTemplate.hpp"

namespace Pbox
{
/// One photo for one slot, already at the slot's size.
struct SlotPhoto
{
    /// The id of the slot this photo fills.
    std::string slot_id;
    /// The photo from prepareSlotPhoto().
    EncodedImage jpeg;
};

/**
 * Shrinks a camera photo to the smallest size that still covers the slot.
 *
 * The camera original is never decoded at full size. Throws ImagingError for
 * a broken JPEG.
 */
EncodedImage prepareSlotPhoto(std::span<const std::byte> camera_jpeg, Size slot);

/**
 * Renders the collage at print size on white and returns it as a JPEG.
 *
 * Each photo fills its slot and is cropped in the middle, so it is never
 * stretched. Everything the template draws after a slot, such as a frame,
 * stays on top. A slot without a photo shows what the template has there.
 * Safe to call from several threads at once. Throws CollageError for an id
 * that is not a photo slot or a failed render, and ImagingError when the
 * result cannot be encoded.
 */
EncodedImage renderCollage(const CollageTemplate &collage, std::span<const SlotPhoto> photos);

/// The print size scaled down so its longer side is at most this long. A smaller print size stays as it is.
Size previewSize(Size print_size, int longest_side);

/// Like renderCollage(), but at the given size, for a look at the result on screen.
EncodedImage renderCollagePreview(const CollageTemplate &collage, std::span<const SlotPhoto> photos, Size size);
} // namespace Pbox
