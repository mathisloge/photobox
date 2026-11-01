// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdexcept>
#include <Pbox/Devices/WebDav/DavPath.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("paths are built and encoded", "[webdav][path]")
{
    const auto address =
        Pbox::parseHttpUrl("http://127.0.0.1:8080/remote.php/dav/files/anna%40example.org/Fotos%20Box/");
    REQUIRE(Pbox::davPath(address, "hochzeit/a b.jpg") ==
            "/remote.php/dav/files/anna%40example.org/Fotos%20Box/hochzeit/a%20b.jpg");
    REQUIRE(Pbox::davPath(address, "") == "/remote.php/dav/files/anna%40example.org/Fotos%20Box");
    REQUIRE(Pbox::davPath(Pbox::parseHttpUrl("http://nas"), "x.jpg") == "/x.jpg");
}
