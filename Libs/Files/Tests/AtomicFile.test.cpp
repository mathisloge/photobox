// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <fstream>
#include <iterator>
#include <string>
#include <Pbox/Files/AtomicFile.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>
#include <unistd.h>

namespace fs = std::filesystem;

namespace
{
std::string contentOf(const std::filesystem::path &file)
{
    std::ifstream stream{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, {}};
}

bool hasTempFiles(const std::filesystem::path &folder)
{
    for (const auto &entry : std::filesystem::directory_iterator{folder})
    {
        if (entry.path().extension() == ".tmp")
        {
            return true;
        }
    }
    return false;
}
} // namespace

TEST_CASE("an atomic write replaces the file and leaves no temp file", "[files][atomicfile]")
{
    const Pbox::Testing::TempDir dir;
    const auto file = dir.path() / "event.json";
    Pbox::writeFileAtomically(file, "a");
    Pbox::writeFileAtomically(file, "b");
    REQUIRE(contentOf(file) == "b");
    REQUIRE_FALSE(hasTempFiles(dir.path()));
}

TEST_CASE("a leftover temp file does not get in the way", "[files][atomicfile]")
{
    const Pbox::Testing::TempDir dir;
    const auto file = dir.path() / "event.json";
    std::ofstream{dir.path() / "event.json.tmp"} << "half a file from a power cut";
    Pbox::writeFileAtomically(file, "{}\n");
    REQUIRE(contentOf(file) == "{}\n");
    REQUIRE_FALSE(hasTempFiles(dir.path()));
}

TEST_CASE("a write into a read-only folder throws and keeps the old file", "[files][atomicfile]")
{
    if (geteuid() == 0)
    {
        SKIP("root ignores file permissions");
    }
    const Pbox::Testing::TempDir dir;
    const auto file = dir.path() / "event.json";
    Pbox::writeFileAtomically(file, "old");
    std::filesystem::permissions(dir.path(), std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
    REQUIRE_THROWS_AS(Pbox::writeFileAtomically(file, "new"), std::filesystem::filesystem_error);
    REQUIRE(contentOf(file) == "old");
}

TEST_CASE("the file gets the asked-for permissions", "[files]")
{
    const Pbox::Testing::TempDir dir;
    const auto file = dir.path() / "secret.json";
    Pbox::writeFileAtomically(file, std::string_view{"{}"}, fs::perms::owner_read | fs::perms::owner_write);
    REQUIRE(fs::status(file).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
    // Replacing it keeps what was asked for, not what the old file had.
    Pbox::writeFileAtomically(file, std::string_view{"{}"});
    REQUIRE(fs::status(file).permissions() ==
            (fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read));
}
