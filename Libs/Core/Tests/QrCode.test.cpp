// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <string>
#include <Pbox/Core/QrCode.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("a short text fits the smallest code", "[core][qr]")
{
    const auto code = Pbox::encodeQr("HELLO");
    REQUIRE(code.has_value());
    REQUIRE(code->size == 21);
    // The three finder patterns sit in the corners, each framed by a light separator.
    REQUIRE(code->dark(0, 0));
    REQUIRE(code->dark(20, 0));
    REQUIRE(code->dark(0, 20));
    REQUIRE_FALSE(code->dark(7, 7));
}

TEST_CASE("a download link gives a square code", "[core][qr]")
{
    const auto code = Pbox::encodeQr("http://192.168.4.1:8080/d/0123456789abcdef0123456789abcdef/");
    REQUIRE(code.has_value());
    REQUIRE(code->size >= 25);
    REQUIRE(code->size <= 41);
    REQUIRE(code->modules.size() == static_cast<std::size_t>(code->size * code->size));
}

TEST_CASE("too long a text gives no code", "[core][qr]")
{
    REQUIRE_FALSE(Pbox::encodeQr(std::string(3000, 'x')).has_value());
}

TEST_CASE("open and protected Wi-Fi", "[core][qr]")
{
    REQUIRE(Pbox::wifiJoinText("Photobox", "") == "WIFI:T:nopass;S:Photobox;;");
    REQUIRE(Pbox::wifiJoinText("Photobox", "geheim123") == "WIFI:T:WPA;S:Photobox;P:geheim123;;");
}

TEST_CASE("special characters are escaped", "[core][qr]")
{
    REQUIRE(Pbox::wifiJoinText(R"(a;b,c:d\e"f)", "p;w") == R"(WIFI:T:WPA;S:a\;b\,c\:d\\e\"f;P:p\;w;;)");
}
