// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <string>
#include <string_view>
#include <vector>
#include <Pbox/Devices/EspHome/EventStream.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
// Shaped like the state events of the ESPHome web server API, with the
// name_id that devices from 2026.1.3 to 2026.8 send next to the legacy id.
constexpr std::string_view kPressed =
    "event: state\n"
    "data: {\"id\":\"binary_sensor-phototriggerbutton\",\"name_id\":\"binary_sensor/PhotoTriggerButton\","
    "\"value\":true,\"state\":\"ON\"}\n\n";
constexpr std::string_view kLight = "event: state\n"
                                    "data: {\"id\":\"light/StatusLight\",\"state\":\"ON\",\"brightness\":255,"
                                    "\"color\":{\"r\":255,\"g\":255,\"b\":255},\"effect\":\"IdleMode\"}\n\n";
} // namespace

TEST_CASE("state events are parsed in any pieces", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    for (const char c : kPressed)
    {
        parser.feed(std::string_view{&c, 1});
    }
    REQUIRE(parser.take() == std::vector<Pbox::StateEvent>{{.id = "binary_sensor/PhotoTriggerButton", .value = true}});
    REQUIRE(parser.take().empty());
}

TEST_CASE("name_id wins over the legacy id", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    parser.feed(kPressed);
    parser.feed("event: state\ndata: {\"id\":\"binary_sensor-phototriggerbutton\",\"value\":false}\n\n");
    parser.feed(kLight);
    REQUIRE(parser.take() == std::vector<Pbox::StateEvent>{{.id = "binary_sensor/PhotoTriggerButton", .value = true},
                                                           {.id = "binary_sensor-phototriggerbutton", .value = false},
                                                           {.id = "light/StatusLight", .value = std::nullopt}});
}

TEST_CASE("other events are skipped", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    parser.feed("event: ping\ndata: {\"title\":\"photobox\"}\n\nevent: log\ndata: hello\n\n");
    REQUIRE(parser.take().empty());
    REQUIRE(parser.malformed() == 0);
}

TEST_CASE("malformed data is counted, not fatal", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    parser.feed("event: state\ndata: {nope\n\n");
    parser.feed(kPressed);
    REQUIRE(parser.malformed() == 1);
    REQUIRE(parser.take().size() == 1);
}

TEST_CASE("CRLF line endings work", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    parser.feed("event: state\r\ndata: {\"id\":\"binary_sensor/PhotoTriggerButton\",\"value\":false}\r\n\r\n");
    REQUIRE(parser.take() == std::vector<Pbox::StateEvent>{{.id = "binary_sensor/PhotoTriggerButton", .value = false}});
}

TEST_CASE("an endless line is dropped, and the stream goes on", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    const std::string noise(1024, 'x');
    for (int piece = 0; piece < 100; ++piece)
    {
        parser.feed(noise);
    }
    parser.feed("\n\n");
    parser.feed(kPressed);
    REQUIRE(parser.malformed() == 1);
    REQUIRE(parser.take().size() == 1);
}

// The tail of the line is never buffered. The result is the same as parsing it, so this guards the count.
TEST_CASE("the rest of an endless line is skipped, even when it ends a read", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    parser.feed("event: state\n");
    parser.feed("data: " + std::string(70 * 1024, 'x'));
    parser.feed(std::string(100, 'x'));
    parser.feed("\n");
    parser.feed("\n");
    REQUIRE(parser.malformed() == 1);
    parser.feed(kPressed);
    REQUIRE(parser.take().size() == 1);
    REQUIRE(parser.malformed() == 1);
}

TEST_CASE("an event too large to be real is dropped", "[esphome][stream]")
{
    Pbox::EventStreamParser parser;
    const std::string line = "data: " + std::string(1024, 'x') + "\n";
    parser.feed("event: state\n");
    for (int piece = 0; piece < 100; ++piece)
    {
        parser.feed(line);
    }
    parser.feed("\n");
    parser.feed(kPressed);
    REQUIRE(parser.malformed() == 1);
    REQUIRE(parser.take().size() == 1);
}
