// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <expected>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <Pbox/Box/EventFonts.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>

namespace fs = std::filesystem;

namespace
{
// Counts registrations, because lunasvg's own font table cannot be read back.
struct Rig
{
    Pbox::Testing::TempDir dir;
    fs::path folder{dir.path() / "event"};
    std::vector<fs::path> registered;
    Pbox::EventFonts fonts{[this](const fs::path &file) -> std::expected<std::string, std::string> {
        registered.push_back(file);
        if (file.filename() == "broken.ttf")
        {
            return std::unexpected("this is no font");
        }
        return file.stem().string();
    }};

    fs::path write(const std::string &name) const
    {
        const auto file = folder / "fonts" / name;
        fs::create_directories(file.parent_path());
        std::ofstream{file};
        return file;
    }
};
} // namespace

TEST_CASE("load registers each file once, in sorted order", "[box][fonts]")
{
    Rig rig;
    const auto b = rig.write("b.ttf");
    const auto a = rig.write("a.ttf");
    rig.fonts.load(rig.folder);
    rig.fonts.load(rig.folder);
    REQUIRE(rig.registered == std::vector<fs::path>{a, b});
}

TEST_CASE("a file that load was refused is not tried again", "[box][fonts]")
{
    Rig rig;
    rig.write("broken.ttf");
    rig.fonts.load(rig.folder);
    rig.fonts.load(rig.folder);
    REQUIRE(rig.registered.size() == 1);
}

TEST_CASE("a font added is not registered again by load", "[box][fonts]")
{
    Rig rig;
    const auto file = rig.write("a.ttf");
    const auto family = rig.fonts.add(file);
    REQUIRE(family == "a");
    rig.fonts.load(rig.folder);
    REQUIRE(rig.registered == std::vector<fs::path>{file});
}

TEST_CASE("add reports a refusal and may try the same file again", "[box][fonts]")
{
    Rig rig;
    const auto file = rig.write("broken.ttf");
    const auto refused = rig.fonts.add(file);
    REQUIRE_FALSE(refused.has_value());
    REQUIRE(refused.error() == "this is no font");
    REQUIRE_FALSE(rig.fonts.add(file).has_value());
    REQUIRE(rig.registered.size() == 2);
}

TEST_CASE("a folder without fonts is the same as an empty one", "[box][fonts]")
{
    Rig rig;
    rig.fonts.load(rig.dir.path() / "nothing-here");
    REQUIRE(rig.registered.empty());
}
