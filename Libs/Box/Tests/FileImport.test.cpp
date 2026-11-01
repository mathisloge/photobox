// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <Pbox/Box/FileImport.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>

namespace fs = std::filesystem;

namespace
{
void writeText(const fs::path &file, std::string_view text)
{
    fs::create_directories(file.parent_path());
    std::ofstream{file, std::ios::binary} << text;
}

std::string contentOf(const fs::path &file)
{
    std::ifstream in{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, {}};
}

std::vector<std::string> namesIn(const fs::path &folder)
{
    std::vector<std::string> names;
    for (const auto &entry : fs::directory_iterator{folder})
    {
        names.push_back(entry.path().filename().string());
    }
    std::ranges::sort(names);
    return names;
}
} // namespace

TEST_CASE("a second import gets a new name", "[box][files]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "stick" / "a.svg", "<svg id='1'/>");
    const auto into = dir.path() / "event" / "templates";
    const auto first = Pbox::importFile(dir.path() / "stick" / "a.svg", into);
    const auto second = Pbox::importFile(dir.path() / "stick" / "a.svg", into);
    REQUIRE(first == fs::path{"a.svg"});
    REQUIRE(second == fs::path{"a-2.svg"});
    REQUIRE(contentOf(into / "a.svg") == "<svg id='1'/>");
    REQUIRE(contentOf(into / "a-2.svg") == "<svg id='1'/>");
}

TEST_CASE("every further import gets the next number", "[box][files]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "stick" / "a.svg", "<svg/>");
    const auto into = dir.path() / "templates";
    for (int i = 0; i < 2; ++i)
    {
        REQUIRE(Pbox::importFile(dir.path() / "stick" / "a.svg", into).has_value());
    }
    REQUIRE(Pbox::importFile(dir.path() / "stick" / "a.svg", into) == fs::path{"a-3.svg"});
}

TEST_CASE("a folder is not taken as a file", "[box][files]")
{
    const Pbox::Testing::TempDir dir;
    fs::create_directories(dir.path() / "stick" / "rahmen.svg");
    const auto into = dir.path() / "templates";
    REQUIRE_FALSE(Pbox::importFile(dir.path() / "stick" / "rahmen.svg", into).has_value());
    REQUIRE((not fs::exists(into) or namesIn(into).empty()));
}

TEST_CASE("a copy can only be read by the box itself", "[box][files]")
{
    const Pbox::Testing::TempDir dir;
    const auto source = dir.path() / "stick" / "nas.pem";
    writeText(source, "-----BEGIN CERTIFICATE-----");
    fs::permissions(source, fs::perms::all);
    const auto into = dir.path() / "certificates";
    REQUIRE(Pbox::importFile(source, into).has_value());
    REQUIRE((fs::status(into / "nas.pem").permissions() & (fs::perms::group_all | fs::perms::others_all)) ==
            fs::perms::none);
}

TEST_CASE("a source that vanishes leaves nothing behind", "[box][files]")
{
    const Pbox::Testing::TempDir dir;
    const auto into = dir.path() / "templates";
    const auto imported = Pbox::importFile(dir.path() / "gone" / "a.svg", into);
    REQUIRE_FALSE(imported.has_value());
    REQUIRE_FALSE(imported.error().empty());
    // No copy and no half-written temp file stays in the event.
    REQUIRE((not fs::exists(into) or namesIn(into).empty()));
}
