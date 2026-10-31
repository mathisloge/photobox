// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
#include <Pbox/Collage/CollageTemplate.hpp>
#include <Pbox/Collage/Render.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
const std::filesystem::path kTestDir{PBOX_COLLAGE_TEST_DIR};

struct Rgb
{
    int r;
    int g;
    int b;
};

Pbox::CollageTemplate twoSlots()
{
    auto collage = Pbox::CollageTemplate::load(kTestDir / "Templates" / "two-slots.svg");
    REQUIRE(collage.has_value());
    return std::move(*collage);
}

// A JPEG with one colour on its left half and another on its right half.
Pbox::EncodedImage twoColours(Pbox::Size size, Rgb left, Rgb right)
{
    Pbox::PixelBuffer pixels{size};
    auto rgba = pixels.rgba();
    for (int y = 0; y < size.height; ++y)
    {
        for (int x = 0; x < size.width; ++x)
        {
            const auto colour = x < size.width / 2 ? left : right;
            const auto at = (static_cast<std::size_t>(y) * size.width + x) * 4;
            rgba[at] = static_cast<std::uint8_t>(colour.r);
            rgba[at + 1] = static_cast<std::uint8_t>(colour.g);
            rgba[at + 2] = static_cast<std::uint8_t>(colour.b);
            rgba[at + 3] = 255;
        }
    }
    return Pbox::encodeJpeg(pixels.view());
}

Pbox::EncodedImage solid(Rgb colour)
{
    return twoColours({600, 400}, colour, colour);
}

std::vector<Pbox::SlotPhoto> photos(Pbox::EncodedImage first, Pbox::EncodedImage second)
{
    std::vector<Pbox::SlotPhoto> result;
    result.push_back({.slot_id = "photo1", .jpeg = std::move(first)});
    result.push_back({.slot_id = "photo2", .jpeg = std::move(second)});
    return result;
}

Rgb pixelAt(const Pbox::PixelBuffer &image, int x, int y)
{
    const auto rgba = image.view().rgba;
    const auto at = (static_cast<std::size_t>(y) * image.size().width + x) * 4;
    return {rgba[at], rgba[at + 1], rgba[at + 2]};
}

Pbox::PixelBuffer decoded(const Pbox::EncodedImage &jpeg)
{
    return Pbox::decodeJpegScaled(jpeg.bytes(), Pbox::readJpegSize(jpeg.bytes()));
}

// Millimetres in the 150 × 100 mm test template to pixels at print size.
int px(double mm, double page_mm, int page_px)
{
    return static_cast<int>(std::lround(mm / page_mm * page_px));
}
} // namespace

TEST_CASE("a slot photo covers its slot", "[collage][render]")
{
    const Pbox::Size slot{709, 945};
    const auto camera = Pbox::encodeJpeg(Pbox::makeTestPattern({3000, 2000}, 1).view());
    const auto photo = Pbox::prepareSlotPhoto(camera.bytes(), slot);
    const auto size = Pbox::readJpegSize(photo.bytes());
    REQUIRE(size.width >= slot.width);
    REQUIRE(size.height >= slot.height);
    // A wide photo in a tall slot needs extra width, so only the limiting side stays close to the slot.
    REQUIRE((size.width <= 2 * slot.width + 1 or size.height <= 2 * slot.height + 1));
}

TEST_CASE("photos land in their slots", "[collage][render]")
{
    const auto collage = twoSlots();
    const auto print = collage.printSize();
    const auto image = decoded(Pbox::renderCollage(collage, photos(solid({255, 0, 0}), solid({0, 255, 0}))));
    REQUIRE(image.size() == print);

    const auto first = pixelAt(image, px(40, 150, print.width), px(50, 100, print.height));
    REQUIRE(first.r > 200);
    REQUIRE(first.g < 60);
    const auto second = pixelAt(image, px(110, 150, print.width), px(50, 100, print.height));
    REQUIRE(second.g > 200);
    REQUIRE(second.r < 60);
    const auto background = pixelAt(image, 20, 1100);
    REQUIRE(std::abs(background.r - 0x33) <= 12);
    REQUIRE(std::abs(background.g - 0x66) <= 12);
    REQUIRE(std::abs(background.b - 0x99) <= 12);
}

TEST_CASE("frames drawn after a photo stay on top", "[collage][render]")
{
    const auto collage = twoSlots();
    const auto print = collage.printSize();
    const auto image = decoded(Pbox::renderCollage(collage, photos(solid({255, 0, 0}), solid({0, 255, 0}))));
    const auto frame = pixelAt(image, px(110, 150, print.width), px(14, 100, print.height));
    REQUIRE(frame.r < 40);
    REQUIRE(frame.g < 40);
    REQUIRE(frame.b < 40);
}

TEST_CASE("a wide photo fills a tall slot without stretching", "[collage][render]")
{
    const auto collage = twoSlots();
    const auto print = collage.printSize();
    // Red, green and blue thirds. A 3:1 photo in a 3:4 slot only shows its middle quarter
    // when it is cropped, so every edge of the slot must be green.
    Pbox::PixelBuffer bands{{3000, 1000}};
    auto rgba = bands.rgba();
    for (int y = 0; y < 1000; ++y)
    {
        for (int x = 0; x < 3000; ++x)
        {
            const auto at = (static_cast<std::size_t>(y) * 3000 + x) * 4;
            rgba[at] = x < 1000 ? 255 : 0;
            rgba[at + 1] = x >= 1000 and x < 2000 ? 255 : 0;
            rgba[at + 2] = x >= 2000 ? 255 : 0;
            rgba[at + 3] = 255;
        }
    }
    const auto image = decoded(Pbox::renderCollage(collage, photos(Pbox::encodeJpeg(bands.view()), solid({0, 0, 0}))));
    const int left = px(10, 150, print.width) + 4;
    const int right = px(70, 150, print.width) - 4;
    const int top = px(10, 100, print.height) + 4;
    const int bottom = px(90, 100, print.height) - 4;
    const int middle_x = px(40, 150, print.width);
    const int middle_y = px(50, 100, print.height);
    // Stretching would show red and blue at the sides. Letterboxing would show the background above and below.
    for (const auto &[x, y] : {std::pair{left, middle_y}, {right, middle_y}, {middle_x, top}, {middle_x, bottom}})
    {
        const auto colour = pixelAt(image, x, y);
        INFO("pixel " << x << "," << y << " is " << colour.r << "," << colour.g << "," << colour.b);
        REQUIRE(colour.g > 200);
        REQUIRE(colour.r < 60);
        REQUIRE(colour.b < 60);
    }
}

TEST_CASE("rendering matches the golden image", "[collage][render][golden]")
{
    const auto collage = twoSlots();
    const auto camera1 = Pbox::encodeJpeg(Pbox::makeTestPattern({3000, 2000}, 1).view());
    const auto camera2 = Pbox::encodeJpeg(Pbox::makeTestPattern({3000, 2000}, 2).view());
    const auto slots = collage.slots(std::vector<std::string>{"photo1", "photo2"});
    REQUIRE(slots.has_value());
    const auto rendered = Pbox::renderCollage(collage,
                                              photos(Pbox::prepareSlotPhoto(camera1.bytes(), slots->at(0).size),
                                                     Pbox::prepareSlotPhoto(camera2.bytes(), slots->at(1).size)));

    const auto golden_file = kTestDir / "Golden" / "two-slots.jpg";
    if (const char *update = std::getenv("PBOX_UPDATE_GOLDEN"); update != nullptr and std::string_view{update} == "1")
    {
        std::ofstream{golden_file, std::ios::binary}.write(reinterpret_cast<const char *>(rendered.bytes().data()),
                                                           static_cast<std::streamsize>(rendered.bytes().size()));
        SKIP("The golden image was written. Look at it before committing it.");
    }
    std::ifstream stream{golden_file, std::ios::binary};
    REQUIRE(stream);
    std::vector<std::byte> golden_bytes;
    for (auto it = std::istreambuf_iterator<char>{stream}; it != std::istreambuf_iterator<char>{}; ++it)
    {
        golden_bytes.push_back(static_cast<std::byte>(*it));
    }
    const Pbox::EncodedImage golden_jpeg{std::move(golden_bytes)};

    const auto actual = decoded(rendered);
    const auto golden = decoded(golden_jpeg);
    REQUIRE(actual.size() == golden.size());
    const auto a = actual.view().rgba;
    const auto g = golden.view().rgba;
    double total{0};
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (i % 4 != 3)
        {
            total += std::abs(int{a[i]} - int{g[i]});
        }
    }
    const double mean = total / (static_cast<double>(a.size()) * 3.0 / 4.0);
    REQUIRE(mean < 3.0);

    // A small broken area would hide in the whole-image mean, so every tile is checked on its own too.
    constexpr int kTile = 64;
    const auto size = actual.size();
    double worst{0};
    for (int top = 0; top + kTile <= size.height; top += kTile)
    {
        for (int left = 0; left + kTile <= size.width; left += kTile)
        {
            double tile_total{0};
            for (int y = top; y < top + kTile; ++y)
            {
                for (int x = left; x < left + kTile; ++x)
                {
                    const auto at = (static_cast<std::size_t>(y) * size.width + x) * 4;
                    for (std::size_t channel = 0; channel < 3; ++channel)
                    {
                        tile_total += std::abs(int{a[at + channel]} - int{g[at + channel]});
                    }
                }
            }
            worst = std::max(worst, tile_total / (kTile * kTile * 3.0));
        }
    }
    INFO("worst tile difference " << worst);
    REQUIRE(worst < 12.0);
}

TEST_CASE("an unknown slot id fails the render", "[collage][render]")
{
    std::vector<Pbox::SlotPhoto> wrong;
    wrong.push_back({.slot_id = "photo9", .jpeg = solid({1, 2, 3})});
    REQUIRE_THROWS_AS(Pbox::renderCollage(twoSlots(), wrong), Pbox::CollageError);
}

TEST_CASE("only photo slots can be filled", "[collage][render]")
{
    std::vector<Pbox::SlotPhoto> wrong;
    wrong.push_back({.slot_id = "frame", .jpeg = solid({1, 2, 3})});
    REQUIRE_THROWS_AS(Pbox::renderCollage(twoSlots(), wrong), Pbox::CollageError);
}

TEST_CASE("renders can run on several threads at once", "[collage][render]")
{
    const auto collage = twoSlots();
    std::array<Pbox::Size, 4> sizes{};
    {
        std::vector<std::jthread> threads;
        for (std::size_t i = 0; i < sizes.size(); ++i)
        {
            threads.emplace_back([&, i] {
                sizes[i] = Pbox::readJpegSize(
                    Pbox::renderCollage(collage, photos(solid({255, 0, 0}), solid({0, 0, 255}))).bytes());
            });
        }
    }
    for (const auto size : sizes)
    {
        REQUIRE(size == collage.printSize());
    }
}
