// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdexcept>
#include <Pbox/Devices/WebDav/DavPath.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("addresses are taken apart", "[webdav][path]")
{
    REQUIRE(Pbox::parseDavUrl("https://cloud.example.org/remote.php/dav/files/anna/Photobox") ==
            Pbox::DavAddress{.tls = true,
                             .host = "cloud.example.org",
                             .port = "443",
                             .base_path = "/remote.php/dav/files/anna/Photobox"});
    REQUIRE(Pbox::parseDavUrl("http://nas:5005") ==
            Pbox::DavAddress{.tls = false, .host = "nas", .port = "5005", .base_path = ""});
}

TEST_CASE("paths are built and encoded", "[webdav][path]")
{
    const auto address =
        Pbox::parseDavUrl("http://127.0.0.1:8080/remote.php/dav/files/anna%40example.org/Fotos%20Box/");
    REQUIRE(Pbox::davPath(address, "hochzeit/a b.jpg") ==
            "/remote.php/dav/files/anna%40example.org/Fotos%20Box/hochzeit/a%20b.jpg");
    REQUIRE(Pbox::davPath(address, "") == "/remote.php/dav/files/anna%40example.org/Fotos%20Box");
    REQUIRE(Pbox::davPath(Pbox::parseDavUrl("http://nas"), "x.jpg") == "/x.jpg");
}

TEST_CASE("bad addresses are refused", "[webdav][path]")
{
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("ftp://x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("https://"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("https://:443/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("https://anna:secret@cloud/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("https://cloud:http/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("https://cloud/x?y"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("http://cloud:70000/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("http://cloud:0/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseDavUrl("http://cloud:99999999999/x"), std::invalid_argument);
}
