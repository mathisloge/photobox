// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "StorageTargets.hpp"
#include <vector>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("a storage target that names no kind is left out and shown", "[box][status]")
{
    std::vector<Pbox::DeviceStatus> left_out;
    const auto targets = Pbox::makeStorageTargets({{.id = "cloud"}}, {}, left_out);
    REQUIRE(targets.empty());
    REQUIRE(left_out.size() == 1);
    REQUIRE(left_out.front().name == "cloud");
    REQUIRE(left_out.front().kind == Pbox::DeviceKind::StorageTarget);
    REQUIRE(left_out.front().health == Pbox::DeviceHealth::Error);
    REQUIRE(left_out.front().detail == "names no kind of storage");
}

TEST_CASE("a CA file reaches the target", "[box][storage]")
{
    Pbox::WebDavSettings settings{.url = "https://nas/dav", .user = "box", .password = "x"};
    REQUIRE_FALSE(Pbox::webDavOptionsFrom(settings, "/data").ca_file.has_value());
    settings.ca_file = "certificates/nas.pem";
    const auto options = Pbox::webDavOptionsFrom(settings, "/data");
    REQUIRE(options.ca_file == std::filesystem::path{"/data/certificates/nas.pem"});
}

TEST_CASE("a certificate that cannot be read leaves the target out and says why", "[box][storage]")
{
    std::vector<Pbox::DeviceStatus> left_out;
    Pbox::WebDavSettings settings{.url = "https://nas/dav", .user = "box", .password = "geheim"};
    settings.ca_file = "certificates/gone.pem";
    const auto targets = Pbox::makeStorageTargets({{.id = "nas", .webdav = settings}}, "/nowhere", left_out);
    REQUIRE(targets.empty());
    REQUIRE(left_out.size() == 1);
    REQUIRE(left_out.front().detail.contains("gone.pem"));
}

TEST_CASE("the password never shows in a status row", "[box][storage]")
{
    for (const auto *url : {"ftp://nas/dav", "https://anna:geheim@nas/dav", "https://anna:geh eim@nas/dav"})
    {
        CAPTURE(url);
        std::vector<Pbox::DeviceStatus> left_out;
        const Pbox::WebDavSettings settings{.url = url, .user = "anna", .password = "geheim"};
        const auto targets = Pbox::makeStorageTargets({{.id = "nas", .webdav = settings}}, "/data", left_out);
        REQUIRE(targets.empty());
        REQUIRE(left_out.size() == 1);
        REQUIRE_FALSE(left_out.front().detail.contains("geh"));
        REQUIRE_FALSE(left_out.front().name.contains("geh"));
    }
}
