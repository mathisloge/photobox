// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdexcept>
#include <Pbox/Net/Url.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("addresses are taken apart", "[net][url]")
{
    REQUIRE(Pbox::parseHttpUrl("https://cloud.example.org/remote.php/dav/files/anna/Photobox") ==
            Pbox::HttpAddress{.tls = true,
                              .host = "cloud.example.org",
                              .port = "443",
                              .base_path = "/remote.php/dav/files/anna/Photobox"});
    REQUIRE(Pbox::parseHttpUrl("http://nas:5005") ==
            Pbox::HttpAddress{.tls = false, .host = "nas", .port = "5005", .base_path = ""});
}

TEST_CASE("bad addresses are refused", "[net][url]")
{
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("ftp://x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://:443/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://anna:secret@cloud/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://cloud:http/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://cloud/x?y"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("http://cloud:70000/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("http://cloud:0/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("http://cloud:99999999999/x"), std::invalid_argument);
}

TEST_CASE("a host with a space or a backslash is refused", "[net][url]")
{
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://clo ud/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://clo\\ud/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://clo%20ud/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://[::1]/x"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("https://cloud/x#y"), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::parseHttpUrl("HTTPS://cloud/x"), std::invalid_argument);
}

TEST_CASE("a refused address never shows its user and password", "[net][url]")
{
    for (const auto *address : {"ftp://anna:geheim@x/y",
                                "https://anna:geheim@x/y",
                                "https://anna:geh eim@x/y",
                                "cloud:geheim@nas",
                                "https:///anna:geheim@nas",
                                "https://geheim%20x/y"})
    {
        CAPTURE(address);
        try
        {
            Pbox::parseHttpUrl(address);
            FAIL("the address was taken");
        }
        catch (const std::invalid_argument &error)
        {
            REQUIRE_FALSE(std::string_view{error.what()}.contains("geheim"));
            REQUIRE_FALSE(std::string_view{error.what()}.contains("geh eim"));
        }
    }
}

TEST_CASE("a path keeps what was written, without a trailing slash", "[net][url]")
{
    REQUIRE(Pbox::parseHttpUrl("https://cloud/a%20b/c//").base_path == "/a%20b/c");
    REQUIRE(Pbox::parseHttpUrl("http://192.168.4.1:8080/").base_path.empty());
    REQUIRE(Pbox::parseHttpUrl("http://192.168.4.1:8080/").host == "192.168.4.1");
}

TEST_CASE("segments are percent-encoded", "[net][url]")
{
    REQUIRE(Pbox::encodeSegment("Grüße/1:2") == "Gr%C3%BC%C3%9Fe%2F1%3A2");
    REQUIRE(Pbox::encodeSegment("Status Light") == "Status%20Light");
    REQUIRE(Pbox::encodeSegment("a-b_c.d~e") == "a-b_c.d~e");
}

TEST_CASE("an address is shown without its user and password", "[net][url]")
{
    REQUIRE(Pbox::withoutUserInfo("ipp://admin:geheim@10.0.0.5/ipp/print") == "ipp://10.0.0.5/ipp/print");
    REQUIRE(Pbox::withoutUserInfo("selphy") == "selphy");
    REQUIRE(Pbox::withoutUserInfo("ipp://drucker.local/ipp/print") == "ipp://drucker.local/ipp/print");
}

TEST_CASE("a broken address loses its user and password too", "[net][url]")
{
    const auto shown = Pbox::withoutUserInfo("ipp://admin:geh[eim@10.0.0.5/ipp/print");
    REQUIRE_FALSE(shown.contains("geh"));
    REQUIRE_FALSE(shown.contains("admin"));
}

TEST_CASE("a password with an @ or a / in it is not shown either", "[net][url]")
{
    for (const auto *address : {"ipp://admin:ge@heim@10.0.0.5/ipp/print", "ipp://admin:ge/he@im@10.0.0.5/ipp/print"})
    {
        const auto shown = Pbox::withoutUserInfo(address);
        CAPTURE(address, shown);
        REQUIRE_FALSE(shown.contains("ge"));
        REQUIRE_FALSE(shown.contains("he"));
        REQUIRE_FALSE(shown.contains("im"));
        REQUIRE_FALSE(shown.contains("admin"));
    }
}
