// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pages.hpp"
#include <fstream>
#include <string>
#include <vector>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>

using Pbox::Download::PagePhoto;
using Pbox::Download::Pages;

namespace
{
const std::string kId = "0123456789abcdef0123456789abcdef";
const std::string kOther = "fedcba9876543210fedcba9876543210";
} // namespace

TEST_CASE("files are listed newest first, then in order", "[download][pages]")
{
    const Pbox::Testing::TempDir dir;
    Pages pages{dir.path()};
    REQUIRE(pages.add(kId, "photos/shot-1.jpg"));
    REQUIRE(pages.add(kId, "photos/shot-2.jpg"));
    REQUIRE(pages.add(kId, "photos/collage.jpg"));
    REQUIRE(pages.photos(kId) == std::vector<PagePhoto>{{.number = 3, .file = "photos/collage.jpg"},
                                                        {.number = 1, .file = "photos/shot-1.jpg"},
                                                        {.number = 2, .file = "photos/shot-2.jpg"}});
    REQUIRE_FALSE(pages.photos(kOther).has_value());
    // A link's number names the photo by the order it was added, so it never changes.
    REQUIRE(pages.photo(kId, 3) == "photos/collage.jpg");
    REQUIRE(pages.photo(kId, 1) == "photos/shot-1.jpg");
    REQUIRE_FALSE(pages.photo(kId, 4).has_value());
    REQUIRE_FALSE(pages.photo(kId, 0).has_value());
}

TEST_CASE("pages survive a restart", "[download][pages]")
{
    const Pbox::Testing::TempDir dir;
    {
        Pages pages{dir.path()};
        pages.add(kId, "photos/shot-1.jpg");
        pages.add(kId, "photos/collage.jpg");
        pages.add(kOther, "photos/photo.jpg");
    }
    const Pages again{dir.path()};
    REQUIRE(again.photo(kId, 1) == "photos/shot-1.jpg");
    REQUIRE(again.photo(kId, 2) == "photos/collage.jpg");
    REQUIRE(again.photo(kOther, 1) == "photos/photo.jpg");
}

TEST_CASE("unsafe names are refused", "[download][pages]")
{
    const Pbox::Testing::TempDir dir;
    Pages pages{dir.path()};
    for (const std::string file :
         {"photos/a.jpg.tmp", "photos/../box.json", "/etc/passwd", "photos/sub/a.jpg", "photos/a b.jpg", "photos/.jpg"})
    {
        CAPTURE(file);
        REQUIRE_FALSE(pages.add(kId, file));
    }
    REQUIRE_FALSE(pages.add("not-an-id", "photos/a.jpg"));
    REQUIRE_FALSE(pages.photos(kId).has_value());
    REQUIRE(pages.add(kId, "photos/2026-11-14_20-15-03_single_photo.jpg"));
}

TEST_CASE("a broken line costs only itself", "[download][pages]")
{
    const Pbox::Testing::TempDir dir;
    {
        std::ofstream out{dir.path() / "downloads.txt"};
        out << kId << "\tphotos/one.jpg\n";
        out << "NOT-AN-ID\tphotos/two.jpg\n";
        out << kId << "\tphotos/../box.json\n";
        out << kOther << "\tphotos/three.jpg\n";
        // A power cut cut the last line short.
        out << kId << "\tphotos/fo";
    }
    const Pages pages{dir.path()};
    REQUIRE(pages.photo(kId, 1) == "photos/one.jpg");
    REQUIRE_FALSE(pages.photo(kId, 2).has_value());
    REQUIRE(pages.photo(kOther, 1) == "photos/three.jpg");
}

TEST_CASE("a photo shared after a power cut starts a line of its own", "[download][pages]")
{
    const Pbox::Testing::TempDir dir;
    {
        std::ofstream out{dir.path() / "downloads.txt"};
        out << kId << "\tphotos/one.jpg\n";
        out << kId << "\tphotos/tw";
    }
    {
        Pages pages{dir.path()};
        REQUIRE(pages.add(kOther, "photos/three.jpg"));
    }
    const Pages again{dir.path()};
    REQUIRE(again.photo(kId, 1) == "photos/one.jpg");
    REQUIRE(again.photo(kOther, 1) == "photos/three.jpg");
}

TEST_CASE("the page escapes and links its photos", "[download][pages]")
{
    const std::vector<Pbox::Download::PagePhoto> photos{{.number = 1, .file = "photos/collage.jpg"},
                                                        {.number = 3, .file = "photos/shot-2.jpg"}};
    const auto html = Pbox::Download::pageHtml(kId, photos, {.title = "<b>", .save = "Speichern", .not_found = ""});
    REQUIRE(html.contains("&lt;b&gt;"));
    REQUIRE_FALSE(html.contains("<b>"));
    REQUIRE(html.contains("src=\"/d/" + kId + "/1.jpg\""));
    REQUIRE(html.contains("href=\"/d/" + kId + "/1.jpg?save\""));
    REQUIRE(html.contains("src=\"/d/" + kId + "/3.jpg\""));
    REQUIRE(html.contains("download=\"collage.jpg\""));
    REQUIRE_FALSE(html.contains("<script"));
    std::size_t images{0};
    for (auto at = html.find("<img"); at != std::string::npos; at = html.find("<img", at + 1))
    {
        ++images;
    }
    REQUIRE(images == 2);
}
