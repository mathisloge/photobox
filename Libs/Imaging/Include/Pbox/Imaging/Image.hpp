// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace Pbox
{
struct Size
{
    int width{};
    int height{};
    bool operator==(const Size &) const = default;
};

/// Where a part of a picture lies, in fractions of the picture, so it holds for any size the picture is drawn at.
struct SlotBox
{
    double x{};
    double y{};
    double width{};
    double height{};
    bool operator==(const SlotBox &) const = default;
};

/// Borrowed, tightly packed RGBA8888 pixels. The row stride is always width * 4.
struct ImageView
{
    Size size;
    std::span<const std::uint8_t> rgba;
};

/**
 * The original bytes of a camera photo.
 *
 * A photo can be several megabytes, so it is never copied. It has exactly one
 * owner at a time and moves along the pipeline until storage takes it.
 */
class EncodedImage
{
  public:
    EncodedImage() = default;
    explicit EncodedImage(std::vector<std::byte> bytes) noexcept;
    EncodedImage(EncodedImage &&) noexcept = default;
    EncodedImage &operator=(EncodedImage &&) noexcept = default;
    EncodedImage(const EncodedImage &) = delete;
    EncodedImage &operator=(const EncodedImage &) = delete;
    ~EncodedImage() = default;

    std::span<const std::byte> bytes() const noexcept;

    /// Hands the bytes on, for example to storage, without copying them.
    std::vector<std::byte> release() && noexcept;

  private:
    std::vector<std::byte> bytes_;
};

/// Owned RGBA8888 pixels. Move-only so a decoded image is never copied by accident.
class PixelBuffer
{
  public:
    PixelBuffer() = default;
    /// Zero-filled. Throws ImagingError for a negative size.
    explicit PixelBuffer(Size size);
    PixelBuffer(PixelBuffer &&) noexcept = default;
    PixelBuffer &operator=(PixelBuffer &&) noexcept = default;
    PixelBuffer(const PixelBuffer &) = delete;
    PixelBuffer &operator=(const PixelBuffer &) = delete;
    ~PixelBuffer() = default;

    Size size() const noexcept;
    std::span<std::uint8_t> rgba() noexcept;
    ImageView view() const noexcept;

  private:
    Size size_;
    std::vector<std::uint8_t> rgba_;
};

class ImagingError : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};
} // namespace Pbox
