// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Base64.hpp"
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>

namespace
{
std::string encoded(std::string_view text)
{
    std::vector<std::byte> bytes;
    for (const char c : text)
    {
        bytes.push_back(static_cast<std::byte>(c));
    }
    return Pbox::encodeBase64(bytes);
}
} // namespace

TEST_CASE("base64 follows RFC 4648", "[collage][base64]")
{
    REQUIRE(encoded("").empty());
    REQUIRE(encoded("f") == "Zg==");
    REQUIRE(encoded("fo") == "Zm8=");
    REQUIRE(encoded("foo") == "Zm9v");
    REQUIRE(encoded("foob") == "Zm9vYg==");
    REQUIRE(encoded("fooba") == "Zm9vYmE=");
    REQUIRE(encoded("foobar") == "Zm9vYmFy");
}

TEST_CASE("base64 keeps every byte value", "[collage][base64]")
{
    const std::vector<std::byte> bytes{std::byte{0x00}, std::byte{0xFF}, std::byte{0x80}};
    REQUIRE(Pbox::encodeBase64(bytes) == "AP+A");
}
