// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <string>
#include <string_view>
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

TEST_CASE("the code reads row by row, as the library draws it", "[core][qr]")
{
    // Taken from qrcodegen_getModule() directly, so a transposed or shifted matrix fails here.
    const std::array<std::string_view, 21> expected{
        "#######..#..#.#######", "#.....#.###...#.....#", "#.###.#..#.##.#.###.#", "#.###.#..###..#.###.#",
        "#.###.#..##.#.#.###.#", "#.....#.###...#.....#", "#######.#.#.#.#######", "........###.#........",
        "....####.#..#.##...#.", "#.###..###...###.####", "##..####.##.#..##..#.", ".###.#..#.###.#.#....",
        "####..######......##.", "........###......#.##", "#######.#...###..#.#.", "#.....#.####.###...#.",
        "#.###.#.#..#...##.#.#", "#.###.#..#.#..#..#.##", "#.###.#..#.#.#.###...", "#.....#....#.##......",
        "#######..#.##..##.#.#",
    };
    const auto code = Pbox::encodeQr("HELLO");
    REQUIRE(code.has_value());
    for (int y = 0; y < code->size; ++y)
    {
        std::string row;
        for (int x = 0; x < code->size; ++x)
        {
            row += code->dark(x, y) ? '#' : '.';
        }
        CHECK(row == expected[static_cast<std::size_t>(y)]);
    }
}

TEST_CASE("outside the square everything is light", "[core][qr]")
{
    const auto code = Pbox::encodeQr("HELLO");
    REQUIRE(code.has_value());
    REQUIRE_FALSE(code->dark(-1, 0));
    REQUIRE_FALSE(code->dark(0, 21));
}

TEST_CASE("error correction never drops below Medium", "[core][qr]")
{
    // The largest code holds 2331 bytes at Medium. Low would hold 2953.
    const auto largest = Pbox::encodeQr(std::string(2331, 'x'));
    REQUIRE(largest.has_value());
    REQUIRE(largest->size == 177);
    REQUIRE_FALSE(Pbox::encodeQr(std::string(2332, 'x')).has_value());
}

TEST_CASE("a NUL is part of the text", "[core][qr]")
{
    using namespace std::string_literals;
    REQUIRE(Pbox::encodeQr("AB\0CD"s) != Pbox::encodeQr("AB"));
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
    // Longer than the library's own buffers, so it is refused before the library sees it.
    REQUIRE_FALSE(Pbox::encodeQr(std::string(4000, 'x')).has_value());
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
