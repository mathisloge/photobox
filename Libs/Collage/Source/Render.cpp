// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Collage/Render.hpp"
#include <algorithm>
#include <cstdint>
#include <format>
#include <Pbox/Imaging/Jpeg.hpp>
#include <lunasvg.h>
#include "Base64.hpp"

namespace Pbox
{
namespace
{
constexpr int kSlotQuality = 92;
constexpr int kCollageQuality = 95;
constexpr std::uint32_t kWhite = 0xFFFFFFFF;
} // namespace

EncodedImage prepareSlotPhoto(std::span<const std::byte> camera_jpeg, Size slot)
{
    const auto pixels = decodeJpegScaled(camera_jpeg, slot);
    return encodeJpeg(pixels.view(), kSlotQuality);
}

EncodedImage renderCollage(const CollageTemplate &collage, std::span<const SlotPhoto> photos)
{
    // Each render works on its own document, so renders never share state.
    const auto document = lunasvg::Document::loadFromData(collage.svg());
    if (document == nullptr)
    {
        throw CollageError{"the template is not a valid SVG"};
    }
    const auto slot_ids = collage.slotIds();
    for (const auto &photo : photos)
    {
        auto slot = document->getElementById(photo.slot_id);
        // Only <image> slots can take a photo. Any other element would ignore it without an error.
        if (slot.isNull() or not std::ranges::contains(slot_ids, photo.slot_id))
        {
            throw CollageError{std::format("the template has no photo slot '{}'", photo.slot_id)};
        }
        // "slice" fills the slot and crops the middle, whatever the template asked for.
        slot.setAttribute("href", "data:image/jpeg;base64," + encodeBase64(photo.jpeg.bytes()));
        slot.setAttribute("preserveAspectRatio", "xMidYMid slice");
    }
    document->updateLayout();

    const auto size = collage.printSize();
    auto bitmap = document->renderToBitmap(size.width, size.height, kWhite);
    if (bitmap.isNull())
    {
        throw CollageError{"the collage could not be rendered"};
    }
    bitmap.convertToRGBA();
    const ImageView view{.size = {bitmap.width(), bitmap.height()},
                         .rgba = std::span<const std::uint8_t>{
                             bitmap.data(), static_cast<std::size_t>(bitmap.stride()) * bitmap.height()}};
    return encodeJpeg(view, kCollageQuality);
}
} // namespace Pbox
