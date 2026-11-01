// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstdlib>
#include <format>
#include <set>
#include <stop_token>
#include <string>
#include <Pbox/Devices/Cups/Queues.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cups/cups.h>
#include "Connect.hpp"
#include "IppEvePrinter.hpp"
#include "PaperSize.hpp"

using namespace std::chrono_literals;

namespace
{

cups_size_t sizeOf(const char *media, int width, int length, int margin)
{
    cups_size_t size{};
    std::format_to_n(size.media, sizeof(size.media) - 1, "{}", media);
    size.width = width;
    size.length = length;
    size.bottom = size.left = size.right = size.top = margin;
    return size;
}
} // namespace

TEST_CASE("a size is labelled in millimetres", "[cups][queues]")
{
    const auto paper = Pbox::Cups::paperSizeFrom(sizeOf("na_index-4x6_4x6in", 10160, 15240, 300), false);
    REQUIRE(paper.media == "na_index-4x6_4x6in");
    REQUIRE(paper.label == "102 × 152 mm");
    REQUIRE_FALSE(paper.borderless);
}

TEST_CASE("a borderless size says so", "[cups][queues]")
{
    const auto paper = Pbox::Cups::paperSizeFrom(sizeOf("na_index-4x6_4x6in", 10160, 15240, 0), true);
    REQUIRE(paper.label == "102 × 152 mm, randlos");
    REQUIRE(paper.borderless);
}

TEST_CASE("no CUPS gives no queues", "[cups][queues]")
{
    // Nothing listens there, so CUPS answers at once with nothing.
    const Pbox::Testing::CupsServerForTest server{std::format("127.0.0.1:{}", Pbox::Testing::freePort())};
    const auto started = std::chrono::steady_clock::now();
    const auto queues = Pbox::listCupsQueues(5s);
    const auto took = std::chrono::steady_clock::now() - started;
    REQUIRE(queues.empty());
    REQUIRE(took < 5s);
}

TEST_CASE("a printer lists its paper sizes with the options to print on them", "[cups][queues]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    const auto sizes = Pbox::listPaperSizes(ipp.uri(), 5s);
    REQUIRE(sizes.has_value());
    REQUIRE_FALSE(sizes->empty());
    // Each size once, so a borderless one never shows a second time as if it had margins.
    std::set<std::string> media;
    for (const auto &paper : *sizes)
    {
        REQUIRE(media.insert(paper.media).second);
        REQUIRE(paper.label.contains("randlos") == paper.borderless);
        REQUIRE(paper.options.contains("media-col"));
    }
}

TEST_CASE("a stopped listing gives no paper sizes", "[cups][queues]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    std::stop_source stop;
    stop.request_stop();
    const auto sizes = Pbox::listPaperSizes(ipp.uri(), 5s, stop.get_token());
    REQUIRE_FALSE(sizes.has_value());
}

TEST_CASE("a queue CUPS does not know is not set up", "[cups][queues]")
{
    const Pbox::Testing::CupsServerForTest server{std::format("127.0.0.1:{}", Pbox::Testing::freePort())};
    const auto opened = Pbox::Cups::Connection::open("nope", 2s);
    REQUIRE_FALSE(opened.has_value());
    REQUIRE(opened.error().contains("is not set up in CUPS"));
}

TEST_CASE("a reason never shows the user and password of an address", "[cups][queues]")
{
    const auto destination = std::format("ipp://admin:geheim@localhost:{}/ipp/print", Pbox::Testing::freePort());
    const auto sizes = Pbox::listPaperSizes(destination, 2s);
    REQUIRE_FALSE(sizes.has_value());
    REQUIRE_FALSE(sizes.error().contains("geheim"));
    REQUIRE_FALSE(sizes.error().contains("admin"));
}

TEST_CASE("a printer that cannot be reached says why", "[cups][queues]")
{
    const auto destination = std::format("ipp://localhost:{}/ipp/print", Pbox::Testing::freePort());
    const auto sizes = Pbox::listPaperSizes(destination, 2s);
    REQUIRE_FALSE(sizes.has_value());
    REQUIRE(sizes.error().contains("cannot be reached"));
}
