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
    REQUIRE(loaded.notes.empty());
}

TEST_CASE("missing files are dropped and unknown targets wait", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    touch(dir.path() / "photos/a.jpg");
    touch(dir.path() / "photos/b.jpg");
    std::ofstream{dir.path() / "uploads.txt"}
        << "cloud\tphotos/b.jpg\nold\tphotos/a.jpg\ncloud\tphotos/gone.jpg\nbroken line\ncloud\tphotos/a.jpg\n";
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"cloud"});
    // The line for the target that is not set up stays, so a typo in box.json costs nothing.
    REQUIRE(loaded.uploads == std::vector<Pbox::QueuedUpload>{
                                  {"cloud", "photos/b.jpg"}, {"old", "photos/a.jpg"}, {"cloud", "photos/a.jpg"}});
    REQUIRE(loaded.notes.size() == 3);
    REQUIRE(loaded.notes[0].contains("waits until"));
    REQUIRE(loaded.notes[1].contains("photos/gone.jpg"));
    REQUIRE(loaded.notes[1].contains("dropped"));
}

TEST_CASE("no queue file is an empty queue", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"cloud"});
    REQUIRE(loaded.uploads.empty());
    REQUIRE(loaded.notes.empty());
}

TEST_CASE("an unreadable queue is marked", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    // A folder where the file belongs cannot be read as a queue.
    std::filesystem::create_directories(dir.path() / "uploads.txt");
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"cloud"});
    REQUIRE_FALSE(loaded.readable);
}
