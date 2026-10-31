// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <vector>
#include <Pbox/Imaging/FramePool.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Scaled decoding picks the smallest size that still covers the target", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 1).view());
    REQUIRE(Pbox::readJpegSize(jpeg.bytes()) == Pbox::Size{1600, 1200});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {400, 300}).size() == Pbox::Size{400, 300});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {390, 290}).size() == Pbox::Size{400, 300});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {401, 300}).size() == Pbox::Size{600, 450});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {4000, 4000}).size() == Pbox::Size{1600, 1200});
}

TEST_CASE("Decoded buffers are tightly packed RGBA", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({64, 32}, 7).view());
    const auto pixels = Pbox::decodeJpegScaled(jpeg.bytes(), {64, 32});
    REQUIRE(pixels.view().rgba.size() == 64U * 32U * 4U);
}

TEST_CASE("Invalid JPEG bytes are reported as ImagingError", "[imaging]")
{
    const std::vector<std::byte> garbage(100, std::byte{0x42});
    REQUIRE_THROWS_AS(Pbox::readJpegSize(garbage), Pbox::ImagingError);
    REQUIRE_THROWS_AS(Pbox::decodeJpegScaled(garbage, {10, 10}), Pbox::ImagingError);
    REQUIRE_THROWS_AS(Pbox::readJpegSize({}), Pbox::ImagingError);
    REQUIRE_THROWS_AS(Pbox::decodeJpegScaled({}, {10, 10}), Pbox::ImagingError);
}

TEST_CASE("Test patterns are deterministic per seed", "[imaging]")
{
    const auto same = [](std::uint32_t a, std::uint32_t b) {
        const auto first = Pbox::makeTestPattern({8, 8}, a);
        const auto second = Pbox::makeTestPattern({8, 8}, b);
        return std::ranges::equal(first.view().rgba, second.view().rgba);
    };
    REQUIRE(same(3, 3));
    REQUIRE_FALSE(same(3, 4));
}

TEST_CASE("Encoding a view whose size does not match its pixels is an error", "[imaging]")
{
    const std::vector<std::uint8_t> too_small(12);
    REQUIRE_THROWS_AS(Pbox::encodeJpeg(Pbox::ImageView{{10, 10}, too_small}), Pbox::ImagingError);
}

TEST_CASE("Releasing an encoded image hands over its bytes", "[imaging]")
{
    std::vector<std::byte> bytes(16, std::byte{0x7});
    const auto *data = bytes.data();
    Pbox::EncodedImage image{std::move(bytes)};
    REQUIRE(image.bytes().data() == data);
    auto released = std::move(image).release();
    REQUIRE(released.data() == data);
    REQUIRE(image.bytes().empty()); // NOLINT(bugprone-use-after-move): checks the moved-from state on purpose
}

TEST_CASE("Colours survive a JPEG round trip", "[imaging]")
{
    Pbox::PixelBuffer flat{{32, 32}};
    for (std::size_t i = 0; i < flat.rgba().size(); i += 4)
    {
        flat.rgba()[i] = 200;
        flat.rgba()[i + 1] = 40;
        flat.rgba()[i + 2] = 90;
        flat.rgba()[i + 3] = 255;
    }
    const auto jpeg = Pbox::encodeJpeg(flat.view());
    const auto decoded = Pbox::decodeJpegScaled(jpeg.bytes(), {32, 32});
    const auto pixel = decoded.view().rgba.subspan(16 * 32 * 4 + 16 * 4, 4);
    const auto near = [](int actual, int expected) { return actual >= expected - 4 and actual <= expected + 4; };
    REQUIRE(near(pixel[0], 200));
    REQUIRE(near(pixel[1], 40));
    REQUIRE(near(pixel[2], 90));
    REQUIRE(pixel[3] == 255);
}

TEST_CASE("A truncated JPEG is an error instead of a half grey image", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({256, 256}, 5).view());
    const auto truncated = jpeg.bytes().first(jpeg.bytes().size() / 2);
    REQUIRE_THROWS_AS(Pbox::decodeJpegScaled(truncated, {256, 256}), Pbox::ImagingError);
}

TEST_CASE("A negative image size is rejected", "[imaging]")
{
    REQUIRE_THROWS_AS(Pbox::PixelBuffer({-1, 10}), Pbox::ImagingError);
}

TEST_CASE("decoding into a pool frame covers the target within the pool size", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 1).view());
    Pbox::FramePool pool{{1280, 960}, 1};
    const auto frame = Pbox::decodeJpegInto(jpeg.bytes(), {640, 360}, pool);
    REQUIRE(frame.has_value());
    REQUIRE(frame->size() == Pbox::Size{800, 600});
}

TEST_CASE("the largest fitting size wins when nothing covers the target", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 1).view());
    Pbox::FramePool pool{{1280, 720}, 1};
    const auto frame = Pbox::decodeJpegInto(jpeg.bytes(), {1280, 720}, pool);
    REQUIRE(frame.has_value());
    REQUIRE(frame->size() == Pbox::Size{800, 600});
}

TEST_CASE("an empty pool skips the frame", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 1).view());
    Pbox::FramePool pool{{1280, 960}, 1};
    const auto held = pool.acquire({16, 16});
    REQUIRE_FALSE(Pbox::decodeJpegInto(jpeg.bytes(), {640, 360}, pool).has_value());
}

TEST_CASE("a preview too large for the pool is an error", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 1).view());
    Pbox::FramePool pool{{64, 48}, 1};
    REQUIRE_THROWS_AS(Pbox::decodeJpegInto(jpeg.bytes(), {64, 48}, pool), Pbox::ImagingError);
    REQUIRE(pool.available() == 1);
}

TEST_CASE("corrupt bytes are an error when decoding into the pool", "[imaging]")
{
    const std::vector<std::byte> garbage(100, std::byte{0x42});
    Pbox::FramePool pool{{1280, 960}, 1};
    REQUIRE_THROWS_AS(Pbox::decodeJpegInto(garbage, {640, 360}, pool), Pbox::ImagingError);
    REQUIRE(pool.available() == 1);
}

TEST_CASE("a truncated live view frame returns its buffer to the pool", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 5).view());
    const auto truncated = jpeg.bytes().first(jpeg.bytes().size() / 2);
    Pbox::FramePool pool{{1280, 960}, 1};
    REQUIRE_THROWS_AS(Pbox::decodeJpegInto(truncated, {640, 360}, pool), Pbox::ImagingError);
    REQUIRE(pool.available() == 1);
}

TEST_CASE("a pool frame holds the same pixels as a scaled decode", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 3).view());
    Pbox::FramePool pool{{1280, 960}, 1};
    const auto frame = Pbox::decodeJpegInto(jpeg.bytes(), {640, 360}, pool);
    const auto reference = Pbox::decodeJpegScaled(jpeg.bytes(), {640, 360});
    REQUIRE(frame.has_value());
    REQUIRE(std::ranges::equal(frame->view().rgba, reference.view().rgba));
}
