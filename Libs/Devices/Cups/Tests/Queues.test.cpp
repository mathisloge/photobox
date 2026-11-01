// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <format>
#include <string>
#include <Pbox/Devices/Cups/Queues.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cups/cups.h>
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
    const auto server = std::format("127.0.0.1:{}", Pbox::Testing::freePort());
    cupsSetServer(server.c_str());
    const auto started = std::chrono::steady_clock::now();
    const auto queues = Pbox::listCupsQueues(5s);
    const auto took = std::chrono::steady_clock::now() - started;
    cupsSetServer(nullptr);
    REQUIRE(queues.empty());
    REQUIRE(took < 5s);
}

TEST_CASE("a printer lists its paper sizes with the options to print on them", "[cups][queues]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    const auto sizes = Pbox::listPaperSizes(ipp.uri(), 5s);
    REQUIRE(sizes.has_value());
    REQUIRE_FALSE(sizes->empty());
    for (const auto &paper : *sizes)
    {
        REQUIRE_FALSE(paper.media.empty());
        REQUIRE(paper.label.ends_with("mm") == not paper.borderless);
        REQUIRE((paper.options.contains("media") or paper.options.contains("media-col")));
    }
}

TEST_CASE("a printer that cannot be reached says why", "[cups][queues]")
{
    const auto destination = std::format("ipp://localhost:{}/ipp/print", Pbox::Testing::freePort());
    const auto sizes = Pbox::listPaperSizes(destination, 2s);
    REQUIRE_FALSE(sizes.has_value());
    REQUIRE(sizes.error().contains("cannot be reached"));
}
