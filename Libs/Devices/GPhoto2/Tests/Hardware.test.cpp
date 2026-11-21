// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <optional>
#include <string>
#include <Pbox/Core/CameraSettings.hpp>
#include <Pbox/Devices/GPhoto2/Device.hpp>
#include <Pbox/Devices/GPhoto2/SettingNames.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <catch2/catch_test_macros.hpp>

// These tests talk to whatever camera is attached. They only build when
// PHOTOBOX_HARDWARE_TESTS is on, and skip when no camera is found.
namespace
{
std::unique_ptr<Pbox::GPhoto2::Device> connectOrSkip()
{
    auto device = Pbox::GPhoto2::makeLibGPhoto2Factory()->connect();
    if (device == nullptr)
    {
        SKIP("No camera attached");
    }
    return device;
}
} // namespace

TEST_CASE("a connected camera captures a preview", "[hardware]")
{
    auto device = connectOrSkip();
    // Some cameras need a moment after enabling live view, so a few tries are allowed.
    std::optional<Pbox::Size> size;
    std::string last_error;
    for (int attempt = 0; attempt < 5 and not size.has_value(); ++attempt)
    {
        try
        {
            size = Pbox::readJpegSize(device->capturePreview().bytes());
        }
        catch (const Pbox::GPhoto2::Error &error)
        {
            last_error = error.what();
        }
    }
    INFO("Last preview error: " << last_error);
    REQUIRE(size.has_value());
    REQUIRE(size->width > 0);
}

TEST_CASE("a connected camera captures a photo", "[hardware]")
{
    auto device = connectOrSkip();
    const auto photo = device->capturePhoto();
    REQUIRE(Pbox::readJpegSize(photo.jpeg.bytes()).width >= 1000);
}

TEST_CASE("a connected camera reports curated settings", "[hardware]")
{
    auto device = connectOrSkip();
    int found{0};
    for (const auto id : Pbox::kCuratedSettings)
    {
        for (const auto name : Pbox::GPhoto2::namesFor(id))
        {
            if (device->readWidget(name).has_value())
            {
                ++found;
                break;
            }
        }
    }
    REQUIRE(found >= 1);
}

TEST_CASE("a RAW+JPEG camera brings back both files", "[hardware]")
{
    auto device = connectOrSkip();
    // Only the first shot tells whether the camera is set to RAW+JPEG at all.
    const auto first = device->capturePhoto();
    if (not first.raw.has_value())
    {
        SKIP("The camera is not set to RAW+JPEG");
    }
    REQUIRE(Pbox::readJpegSize(first.jpeg.bytes()).width > 0);
    REQUIRE_FALSE(first.raw->extension.empty());
    // Four more shots in a row, so a leftover or late file shows as busy, as a wrong pair or as a missing RAW.
    for (int shot = 2; shot <= 5; ++shot)
    {
        const auto photo = device->capturePhoto();
        REQUIRE(Pbox::readJpegSize(photo.jpeg.bytes()).width > 0);
        REQUIRE(photo.raw.has_value());
        REQUIRE_FALSE(photo.raw->extension.empty());
    }
}
