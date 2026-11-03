// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <Pbox/Collage/CollageFonts.hpp>
#include <Pbox/Collage/CollageTemplate.hpp>
#include <Pbox/Collage/Render.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <catch2/catch_test_macros.hpp>

// lunasvg's font table belongs to the whole process, so these tests rely on CTest giving each case its own one.
namespace
{
namespace fs = std::filesystem;

const fs::path kTestDir{PBOX_COLLAGE_TEST_DIR};
const fs::path kGreatVibes{PBOX_COLLAGE_TEST_FONT};
constexpr Pbox::Size kSize{400, 200};

Pbox::CollageTemplate textTemplate()
{
    auto collage = Pbox::CollageTemplate::load(kTestDir / "Templates" / "text.svg");
    REQUIRE(collage.has_value());
    return std::move(*collage);
}

std::ptrdiff_t darkPixels(const Pbox::EncodedImage &image)
{
    const auto pixels = Pbox::decodeJpegScaled(image.bytes(), kSize);
    const auto rgba = pixels.view().rgba;
    std::ptrdiff_t dark{0};
    for (std::size_t at = 0; at + 3 < rgba.size(); at += 4)
    {
        if (rgba[at] < 128 and rgba[at + 1] < 128 and rgba[at + 2] < 128)
        {
            ++dark;
        }
    }
    return dark;
}
} // namespace

TEST_CASE("a template's text uses a registered font", "[collage][fonts]")
{
    const auto before = Pbox::renderCollagePreview(textTemplate(), {}, kSize);
    REQUIRE(Pbox::registerCollageFont(kGreatVibes) == "Great Vibes");
    const auto after = Pbox::renderCollagePreview(textTemplate(), {}, kSize);
    REQUIRE_FALSE(std::ranges::equal(before.bytes(), after.bytes()));
    REQUIRE(darkPixels(after) > 200);
}

TEST_CASE("a file that is no font is refused with its reason", "[collage][fonts]")
{
    const auto file = fs::temp_directory_path() / "pbox-no-font.ttf";
    std::ofstream{file} << "This is plain text.";
    const auto result = Pbox::registerCollageFont(file);
    fs::remove(file);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().contains("pbox-no-font.ttf"));
}

TEST_CASE("a missing file is refused", "[collage][fonts]")
{
    REQUIRE_FALSE(Pbox::registerCollageFont(kTestDir / "does-not-exist.ttf").has_value());
}

TEST_CASE("fonts can be added while another thread renders", "[collage][fonts]")
{
    const auto collage = textTemplate();
    std::array<std::size_t, 10> sizes{};
    std::jthread renderer{[&] {
        for (auto &size : sizes)
        {
            size = Pbox::renderCollagePreview(collage, {}, kSize).bytes().size();
        }
    }};
    REQUIRE(Pbox::registerCollageFont(kGreatVibes).has_value());
    renderer.join();
    REQUIRE(std::ranges::all_of(sizes, [](std::size_t size) { return size > 0; }));
}
