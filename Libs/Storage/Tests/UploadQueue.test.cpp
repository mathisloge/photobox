// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "UploadQueue.hpp"
#include <fstream>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
void touch(const std::filesystem::path &file)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream{file} << "x";
}
} // namespace

TEST_CASE("the queue round-trips", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    touch(dir.path() / "photos/a.jpg");
    touch(dir.path() / "photos/b.jpg");
    const std::vector<Pbox::QueuedUpload> uploads{
        {"cloud", "photos/a.jpg"}, {"nas", "photos/a.jpg"}, {"cloud", "photos/b.jpg"}};
    Pbox::saveUploadQueue(dir.path() / "uploads.txt", uploads);
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"cloud", "nas"});
    REQUIRE(loaded.uploads == uploads);
    REQUIRE(loaded.dropped.empty());
}

TEST_CASE("unknown targets and missing files are dropped", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    touch(dir.path() / "photos/a.jpg");
    touch(dir.path() / "photos/b.jpg");
    std::ofstream{dir.path() / "uploads.txt"}
        << "cloud\tphotos/b.jpg\nold\tphotos/a.jpg\ncloud\tphotos/gone.jpg\nbroken line\ncloud\tphotos/a.jpg\n";
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"cloud"});
    REQUIRE(loaded.uploads == std::vector<Pbox::QueuedUpload>{{"cloud", "photos/b.jpg"}, {"cloud", "photos/a.jpg"}});
    REQUIRE(loaded.dropped.size() == 3);
    REQUIRE(loaded.dropped[1].contains("photos/gone.jpg"));
    REQUIRE(loaded.dropped[1].contains("dropped"));
}

TEST_CASE("no queue file is an empty queue", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"cloud"});
    REQUIRE(loaded.uploads.empty());
    REQUIRE(loaded.dropped.empty());
}
