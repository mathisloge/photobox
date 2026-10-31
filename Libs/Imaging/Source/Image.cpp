// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Imaging/Image.hpp"
#include <utility>

namespace Pbox
{
EncodedImage::EncodedImage(std::vector<std::byte> bytes) noexcept
    : bytes_{std::move(bytes)}
{}

std::span<const std::byte> EncodedImage::bytes() const noexcept
{
    return bytes_;
}

std::vector<std::byte> EncodedImage::release() && noexcept
{
    return std::exchange(bytes_, {});
}

PixelBuffer::PixelBuffer(Size size)
    : size_{size}
    , rgba_(static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * 4)
{}

Size PixelBuffer::size() const noexcept
{
    return size_;
}

std::span<std::uint8_t> PixelBuffer::rgba() noexcept
{
    return rgba_;
}

ImageView PixelBuffer::view() const noexcept
{
    return {.size = size_, .rgba = rgba_};
}
} // namespace Pbox
