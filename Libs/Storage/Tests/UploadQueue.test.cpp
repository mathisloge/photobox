// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "UploadQueue.hpp"
#include <fstream>
#include <streambuf>
#include <string>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
void touch(const std::filesystem::path &file)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream{file} << "x";
}

// Gives its text and then fails, as a disk does when it breaks halfway through a file.
class BreakingBuffer final : public std::streambuf
{
  public:
    explicit BreakingBuffer(std::string text)
        : text_{std::move(text)}
    {
        setg(text_.data(), text_.data(), text_.data() + text_.size());
    }

  protected:
    int_type underflow() override
    {
        throw std::ios_base::failure{"the disk broke"};
    }

  private:
    std::string text_;
};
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

TEST_CASE("a queue file cut by a read error keeps what it read", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    touch(dir.path() / "photos" / "a.jpg");
    touch(dir.path() / "photos" / "b.jpg");
    BreakingBuffer buffer{"cloud\tphotos/a.jpg\ncloud\tphotos/b.jpg\ncloud\tphotos/c"};
    std::istream in{&buffer};
    const auto loaded = Pbox::readUploadQueue(in, dir.path(), {"cloud"});
    REQUIRE(loaded.uploads.size() == 2);
    // The file still holds the lines behind the error, so it must not be replaced.
    REQUIRE_FALSE(loaded.readable);
    REQUIRE(loaded.notes.size() == 1);
}

TEST_CASE("lines of a removed target are dropped", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    touch(dir.path() / "photos" / "a.jpg");
    Pbox::saveUploadQueue(dir.path() / "uploads.txt",
                          {{.target = "cloud", .file = "photos/a.jpg"}, {.target = "nas", .file = "photos/a.jpg"}});
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"nas"}, {"cloud"});
    REQUIRE(loaded.uploads == std::vector<Pbox::QueuedUpload>{{.target = "nas", .file = "photos/a.jpg"}});
    REQUIRE(loaded.readable);
    REQUIRE(loaded.forgotten == 1);
}

TEST_CASE("a photo that cannot be looked at right now is not gone", "[storage][queue]")
{
    const Pbox::Testing::TempDir dir;
    touch(dir.path() / "photos" / "a.jpg");
    Pbox::saveUploadQueue(dir.path() / "uploads.txt", {{.target = "cloud", .file = "photos/a.jpg"}});
    std::filesystem::permissions(dir.path() / "photos", std::filesystem::perms::none);
    // Root may look anywhere, so nothing is hidden from it.
    std::error_code hidden;
    if (std::filesystem::exists(dir.path() / "photos" / "a.jpg", hidden))
    {
        std::filesystem::permissions(dir.path() / "photos", std::filesystem::perms::owner_all);
        SKIP("The tests run as root, so nothing is hidden");
    }
    const auto loaded = Pbox::loadUploadQueue(dir.path() / "uploads.txt", dir.path(), {"cloud"});
    std::filesystem::permissions(dir.path() / "photos", std::filesystem::perms::owner_all);
    REQUIRE(loaded.uploads.size() == 1);
    REQUIRE(Pbox::photoIsGone(dir.path() / "photos" / "b.jpg"));
    REQUIRE_FALSE(Pbox::photoIsGone(dir.path() / "photos" / "a.jpg"));
}
