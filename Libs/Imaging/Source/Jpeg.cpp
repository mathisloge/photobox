// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Imaging/Jpeg.hpp"
#include <limits>
#include <memory>
#include <span>
#include <string_view>
#include <vector>
#include <fmt/format.h>
#include <turbojpeg.h>

namespace Pbox
{
namespace
{
struct HandleDeleter
{
    void operator()(void *handle) const noexcept
    {
        tj3Destroy(handle);
    }
};
using Handle = std::unique_ptr<void, HandleDeleter>;

struct BufferDeleter
{
    void operator()(unsigned char *buffer) const noexcept
    {
        tj3Free(buffer);
    }
};

Handle makeHandle(int init_type)
{
    Handle handle{tj3Init(init_type)};
    if (handle == nullptr)
    {
        throw ImagingError{"Could not create a TurboJPEG handle"};
    }
    return handle;
}

[[noreturn]] void fail(void *handle, std::string_view what)
{
    throw ImagingError{fmt::format("{}: {}", what, tj3GetErrorStr(handle))};
}

std::span<const unsigned char> bytesOf(std::span<const std::byte> jpeg)
{
    if (jpeg.empty())
    {
        throw ImagingError{"The JPEG has no data"};
    }
    return {reinterpret_cast<const unsigned char *>(jpeg.data()), jpeg.size()};
}

Size readHeader(void *handle, std::span<const unsigned char> bytes)
{
    if (tj3DecompressHeader(handle, bytes.data(), bytes.size()) != 0)
    {
        fail(handle, "Could not read the JPEG header");
    }
    return {tj3Get(handle, TJPARAM_JPEGWIDTH), tj3Get(handle, TJPARAM_JPEGHEIGHT)};
}

// Picks the smallest factor of at most 1 that still covers the target, so the
// result can be shown at the target size without visible upscaling.
tjscalingfactor chooseScalingFactor(Size full, Size target)
{
    int count{};
    const tjscalingfactor *factors = tj3GetScalingFactors(&count);
    tjscalingfactor best = TJUNSCALED;
    Size best_size = full;
    for (const auto &factor : std::span{factors, static_cast<std::size_t>(count)})
    {
        if (factor.num > factor.denom)
        {
            continue;
        }
        const Size scaled{TJSCALED(full.width, factor), TJSCALED(full.height, factor)};
        const bool covers = scaled.width >= target.width and scaled.height >= target.height;
        if (covers and scaled.width < best_size.width)
        {
            best = factor;
            best_size = scaled;
        }
    }
    return best;
}
} // namespace

Size readJpegSize(std::span<const std::byte> jpeg)
{
    const auto bytes = bytesOf(jpeg);
    const auto handle = makeHandle(TJINIT_DECOMPRESS);
    return readHeader(handle.get(), bytes);
}

PixelBuffer decodeJpegScaled(std::span<const std::byte> jpeg, Size target)
{
    const auto bytes = bytesOf(jpeg);
    const auto handle = makeHandle(TJINIT_DECOMPRESS);
    // A photo cut short during transfer would otherwise decode with a grey
    // bottom half and only a warning.
    tj3Set(handle.get(), TJPARAM_STOPONWARNING, 1);
    const Size full = readHeader(handle.get(), bytes);

    const auto factor = chooseScalingFactor(full, target);
    if (tj3SetScalingFactor(handle.get(), factor) != 0)
    {
        fail(handle.get(), "Could not set the JPEG scaling factor");
    }
    const Size size{TJSCALED(full.width, factor), TJSCALED(full.height, factor)};

    PixelBuffer pixels{size};
    if (tj3Decompress8(handle.get(), bytes.data(), bytes.size(), pixels.rgba().data(), size.width * 4, TJPF_RGBA) != 0)
    {
        fail(handle.get(), "Could not decode the JPEG");
    }
    return pixels;
}

EncodedImage encodeJpeg(ImageView pixels, int quality)
{
    const auto expected =
        static_cast<std::size_t>(pixels.size.width) * static_cast<std::size_t>(pixels.size.height) * 4;
    if (pixels.size.width <= 0 or pixels.size.height <= 0 or pixels.rgba.size() != expected)
    {
        throw ImagingError{"The pixel buffer does not match its size"};
    }

    const auto handle = makeHandle(TJINIT_COMPRESS);
    tj3Set(handle.get(), TJPARAM_QUALITY, quality);
    tj3Set(handle.get(), TJPARAM_SUBSAMP, TJSAMP_420);

    unsigned char *raw_output{nullptr};
    std::size_t output_size{0};
    const int result = tj3Compress8(handle.get(),
                                    pixels.rgba.data(),
                                    pixels.size.width,
                                    pixels.size.width * 4,
                                    pixels.size.height,
                                    TJPF_RGBA,
                                    &raw_output,
                                    &output_size);
    const std::unique_ptr<unsigned char, BufferDeleter> output{raw_output};
    if (result != 0)
    {
        fail(handle.get(), "Could not encode the JPEG");
    }
    const auto *begin = reinterpret_cast<const std::byte *>(output.get());
    return EncodedImage{std::vector<std::byte>(begin, begin + output_size)};
}
} // namespace Pbox
