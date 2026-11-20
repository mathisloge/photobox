// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <format>
#include <string>
#include <Pbox/Settings/Json.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;
using Pbox::parseBoxSettings;
using Pbox::parseEventSettings;
using Pbox::toJson;

namespace
{
constexpr auto kWedding = std::chrono::year{2026} / std::chrono::November / 14;

Pbox::SettingsProblem eventProblem(std::string_view json)
{
    const auto result = parseEventSettings(json);
    REQUIRE_FALSE(result.has_value());
    return result.error();
}
} // namespace

TEST_CASE("an event round-trips through JSON", "[settings][json]")
{
    Pbox::EventSettings event;
    event.name = "Anna & Ben";
    event.date = kWedding;
    event.countdown = 5s;
    event.sessions = {{.id = "single", .name = "Einzelfoto", .color = {0xC2185B}},
                      {.id = "duo", .name = "Zu zweit", .color = {0x00897B}}};
    event.camera = {{"iso", "400"}};
    const auto back = parseEventSettings(toJson(event));
    REQUIRE(back.has_value());
    REQUIRE(*back == event);
}

TEST_CASE("written JSON is indented and uses the member names", "[settings][json]")
{
    const auto json = toJson(Pbox::EventSettings{});
    REQUIRE(json.contains("\n    \"countdown\": 3"));
    REQUIRE(json.contains("\"color\": \"#C2185B\""));
    REQUIRE(json.contains("\"date\": null"));
    REQUIRE(json.find("\"name\"") < json.find("\"countdown\""));
    REQUIRE(json.ends_with('\n'));
}

TEST_CASE("missing fields keep their defaults", "[settings][json]")
{
    const auto event = parseEventSettings(R"({"name":"X"})");
    REQUIRE(event.has_value());
    REQUIRE(event->name == "X");
    REQUIRE(event->countdown == 3s);
    REQUIRE(event->sessions.size() == 1);
    REQUIRE(event->sessions.front().id == "single");
}

TEST_CASE("an unknown field names its path", "[settings][json]")
{
    const auto problem =
        eventProblem(R"({"sessions":[{"id":"a","name":"A"},{"id":"b","name":"B","colour":"#000000"}]})");
    REQUIRE(problem.field == "sessions[1].colour");
    REQUIRE(problem.message == "unknown setting");
    REQUIRE_FALSE(problem.line.has_value());
}

TEST_CASE("a setting given twice is reported", "[settings][json]")
{
    const auto problem = eventProblem(R"({"countdown":3,"countdown":5})");
    REQUIRE(problem.field == "countdown");
    REQUIRE(problem.message == "is set twice");
}

TEST_CASE("a wrong type names its path", "[settings][json]")
{
    const auto problem = eventProblem(R"({"countdown":"three"})");
    REQUIRE(problem.field == "countdown");
    REQUIRE(problem.message == "expected a whole number");
}

TEST_CASE("a fractional duration is rejected", "[settings][json]")
{
    const auto problem = eventProblem(R"({"countdown":3.5})");
    REQUIRE(problem.field == "countdown");
    REQUIRE(problem.message == "expected a whole number");
}

TEST_CASE("a syntax error names the line", "[settings][json]")
{
    const auto missing_comma = eventProblem("{\n  \"name\": \"x\",\n  \"countdown\": 3\n  \"capture_timeout\": 9\n}\n");
    REQUIRE(missing_comma.line == 4);
    REQUIRE(missing_comma.field.empty());
    REQUIRE(missing_comma.message.contains("comma"));

    const auto trailing_comma = eventProblem("{\n  \"name\": \"x\",\n}\n");
    REQUIRE(trailing_comma.line == 3);

    const auto cut_off = eventProblem("{\n  \"name\": \"x\",\n");
    REQUIRE(cut_off.line == 2);
    REQUIRE(cut_off.message.contains("ends too early"));
}

TEST_CASE("files that are empty or not text never crash", "[settings][json]")
{
    REQUIRE(eventProblem("").message.contains("the file is empty"));
    REQUIRE(eventProblem("   \n\t\n").message.contains("empty"));
    REQUIRE_FALSE(eventProblem("{\n  \"name\": \"x}\n").message.empty());
    REQUIRE(eventProblem("{\"name\": \"x\xff\"}").message.contains("UTF-8"));
    REQUIRE_FALSE(parseBoxSettings("").has_value());
}

TEST_CASE("a byte order mark and CRLF line endings are accepted", "[settings][json]")
{
    const auto event = parseEventSettings("\xEF\xBB\xBF{\r\n  \"countdown\": 4\r\n}");
    REQUIRE(event.has_value());
    REQUIRE(event->countdown == 4s);
}

TEST_CASE("colours are read in any case and written in upper case", "[settings][json]")
{
    const auto event = parseEventSettings(R"({"sessions":[{"id":"a","name":"A","color":"#00ff7f"}]})");
    REQUIRE(event.has_value());
    REQUIRE(event->sessions.front().color.rgb == 0x00FF7F);
    REQUIRE(toJson(*event).contains("\"#00FF7F\""));

    // Bits beyond the colour are never written, so the file always loads again.
    Pbox::EventSettings odd;
    odd.sessions.front().color.rgb = 0xFF123456;
    const auto back = parseEventSettings(toJson(odd));
    REQUIRE(back.has_value());
    REQUIRE(back->sessions.front().color.rgb == 0x123456);

    for (const auto *bad : {R"("00ff7f")", R"("#12345")", R"("#12345g")", R"(16711935)"})
    {
        const auto problem = eventProblem(std::string{R"({"sessions":[{"id":"a","name":"A","color":)"} + bad + "}]}");
        REQUIRE(problem.field == "sessions[0].color");
        REQUIRE(problem.message == "expected a colour like #RRGGBB");
    }
}

TEST_CASE("dates must be real calendar dates", "[settings][json]")
{
    const auto problem = eventProblem(R"({"date":"2026-02-30"})");
    REQUIRE(problem.field == "date");
    REQUIRE(problem.message == "expected a date like 2026-11-14");
    REQUIRE(eventProblem(R"({"date":"14.11.2026"})").field == "date");
    REQUIRE(eventProblem(R"({"date":"-026-11-14"})").field == "date");
    REQUIRE(eventProblem(R"({"date":"2026-+1-14"})").field == "date");

    const auto none = parseEventSettings(R"({"date":null})");
    REQUIRE(none.has_value());
    REQUIRE_FALSE(none->date.has_value());

    const auto set = parseEventSettings(R"({"date":"2026-11-14"})");
    REQUIRE(set.has_value());
    REQUIRE(set->date == kWedding);
}

TEST_CASE("text is escaped", "[settings][json]")
{
    Pbox::EventSettings event;
    event.name = "Er sagte \"Ja\" \\ und dann\nwurde gefeiert 🎉";
    const auto back = parseEventSettings(toJson(event));
    REQUIRE(back.has_value());
    REQUIRE(back->name == event.name);
}

TEST_CASE("box settings round-trip", "[settings][json]")
{
    const auto box = parseBoxSettings(R"({"current_event":"2026-11-14-anna-und-ben","developer_mode":true})");
    REQUIRE(box.has_value());
    REQUIRE(box->current_event == "2026-11-14-anna-und-ben");
    REQUIRE(box->developer_mode);
    REQUIRE(parseBoxSettings(toJson(*box)) == box);
}

TEST_CASE("the root must be an object", "[settings][json]")
{
    const auto problem = eventProblem("[1,2]");
    REQUIRE(problem.message == "expected an object");
    REQUIRE_FALSE(parseBoxSettings("42").has_value());
}

TEST_CASE("problems are described in one line", "[settings][json]")
{
    REQUIRE(Pbox::describe({.file = "box.json", .line = 4, .field = {}, .message = "expected ','"}) ==
            "box.json: line 4: expected ','");
    REQUIRE(Pbox::describe({.file = "event.json", .line = {}, .field = "countdown", .message = "m"}) ==
            "event.json: countdown: m");
    REQUIRE(Pbox::describe({.file = {}, .line = {}, .field = "countdown", .message = "m"}) == "countdown: m");
}

TEST_CASE("a collage session round-trips", "[settings][json][collage]")
{
    Pbox::EventSettings event;
    event.sessions.push_back({.id = "duo",
                              .name = "Collage",
                              .color = {0x00897B},
                              .collage = Pbox::CollageSettings{.template_file = "templates/wedding.svg",
                                                               .slots = {"photo1", "photo2"},
                                                               .capture = Pbox::CaptureMode::Manual}});
    const auto json = toJson(event);
    REQUIRE(json.contains("\"capture\": \"manual\""));
    REQUIRE(json.contains("\"template_file\": \"templates/wedding.svg\""));
    const auto back = parseEventSettings(json);
    REQUIRE(back.has_value());
    REQUIRE(*back == event);
}

TEST_CASE("enum names are checked", "[settings][json][collage]")
{
    const auto problem = eventProblem(
        R"({"sessions":[{"id":"a","name":"A","collage":{"template_file":"t.svg","slots":["p"],"capture":"Manual"}}]})");
    REQUIRE(problem.field == "sessions[0].collage.capture");
    REQUIRE(problem.message == "expected one of: automatic, manual");
}

TEST_CASE("old files without collage fields still load", "[settings][json][collage]")
{
    const auto event = parseEventSettings(R"({"sessions":[{"id":"a","name":"A"}],"countdown":4})");
    REQUIRE(event.has_value());
    REQUIRE_FALSE(event->sessions.front().collage.has_value());
    REQUIRE(event->shot_preview_duration == 2s);
    REQUIRE(event->next_shot_timeout == 60s);
}

TEST_CASE("print settings round-trip", "[settings][json][print]")
{
    Pbox::EventSettings event;
    event.sessions.front().print = Pbox::PrintMode::Always;
    event.sessions.front().max_copies = 5;
    const auto json = toJson(event);
    REQUIRE(json.contains("\"print\": \"always\""));
    REQUIRE(json.contains("\"max_copies\": 5"));
    const auto back = parseEventSettings(json);
    REQUIRE(back.has_value());
    REQUIRE(*back == event);

    const Pbox::BoxSettings box{
        .current_event = "x",
        .printer = Pbox::PrinterSettings{.destination = "Canon_SELPHY", .options = {{"media", "4x6.Borderless"}}}};
    const auto box_back = parseBoxSettings(toJson(box));
    REQUIRE(box_back.has_value());
    REQUIRE(*box_back == box);
}

TEST_CASE("whole numbers are checked", "[settings][json][print]")
{
    for (const auto *copies : {"2.5", "99999999999", "\"2\""})
    {
        const auto problem =
            eventProblem(std::format(R"({{"sessions":[{{"id":"a","name":"A","max_copies":{}}}]}})", copies));
        REQUIRE(problem.field == "sessions[0].max_copies");
        REQUIRE(problem.message == "expected a whole number");
    }
}

TEST_CASE("old files without print fields still load", "[settings][json][print]")
{
    const auto event = parseEventSettings(R"({"sessions":[{"id":"a","name":"A"}],"countdown":4})");
    REQUIRE(event.has_value());
    REQUIRE(event->sessions.front().print == Pbox::PrintMode::OnRequest);
    REQUIRE(event->sessions.front().max_copies == 3);
    REQUIRE(event->print_confirm_delay == 4s);
    const auto box = parseBoxSettings(R"({"current_event":"x"})");
    REQUIRE(box.has_value());
    REQUIRE_FALSE(box->printer.has_value());
}

TEST_CASE("storage targets round-trip", "[settings][json][storage]")
{
    const Pbox::BoxSettings box{.current_event = "x",
                                .storage = {{.id = "cloud",
                                             .webdav = Pbox::WebDavSettings{
                                                 .url = "https://cloud.example.org/remote.php/dav/files/anna/Fotobox",
                                                 .user = "anna",
                                                 .password = "abcde-fghij",
                                                 .ca_file = "certificates/nas.pem"}}}};
    const auto json = toJson(box);
    REQUIRE(json.contains("\"password\": \"abcde-fghij\""));
    REQUIRE(json.contains("\"ca_file\": \"certificates/nas.pem\""));
    const auto back = parseBoxSettings(json);
    REQUIRE(back.has_value());
    REQUIRE(*back == box);
    const auto old = parseBoxSettings(R"({"current_event":"x","printer":null})");
    REQUIRE(old.has_value());
    REQUIRE(old->storage.empty());
}

TEST_CASE("ESPHome devices round-trip", "[settings][json][esphome]")
{
    const Pbox::BoxSettings box{
        .current_event = "x",
        .esphome = {{.id = "button-1", .kind = Pbox::EspHomeKind::Buzzer, .url = "http://photobox-trigger-1.local"},
                    {.id = "ring", .kind = Pbox::EspHomeKind::CameraLight, .url = "http://photobox-camera.local"}}};
    const auto json = toJson(box);
    REQUIRE(json.contains("\"kind\": \"camera_light\""));
    const auto back = parseBoxSettings(json);
    REQUIRE(back.has_value());
    REQUIRE(*back == box);
}

TEST_CASE("Wi-Fi and phone download round-trip", "[settings][json][phone]")
{
    const Pbox::BoxSettings box{.current_event = "x",
                                .wifi = Pbox::WifiSettings{.ssid = "Photobox", .password = "geheim123"},
                                .phone_download =
                                    Pbox::PhoneDownloadSettings{.address = "http://192.168.4.1:8080", .port = 8080}};
    const auto back = parseBoxSettings(toJson(box));
    REQUIRE(back.has_value());
    REQUIRE(*back == box);
}

TEST_CASE("older files have no Wi-Fi and no phone download", "[settings][json][phone]")
{
    const auto old = parseBoxSettings(R"({"current_event": "x"})");
    REQUIRE(old.has_value());
    REQUIRE_FALSE(old->wifi.has_value());
    REQUIRE_FALSE(old->phone_download.has_value());
}

TEST_CASE("sessions list their buzzers", "[settings][json][esphome]")
{
    Pbox::EventSettings event;
    event.sessions.front().triggers = {"button-1"};
    const auto back = parseEventSettings(toJson(event));
    REQUIRE(back.has_value());
    REQUIRE(*back == event);
    const auto old = parseEventSettings(R"({"sessions":[{"id":"a","name":"A"}]})");
    REQUIRE(old.has_value());
    REQUIRE(old->sessions.front().triggers.empty());
}

TEST_CASE("the theme round-trips", "[settings][json]")
{
    Pbox::EventSettings event;
    event.theme = {.paper = {0x112233}, .ink = {0x445566}, .accent = {0x778899}, .title_font = "fonts/schoen.ttf"};
    const auto json = toJson(event);
    REQUIRE(json.contains("\"paper\": \"#112233\""));
    const auto back = parseEventSettings(json);
    REQUIRE(back.has_value());
    REQUIRE(back->theme == event.theme);
}

TEST_CASE("an old event file gets the default look", "[settings][json]")
{
    const auto old = parseEventSettings(R"({"name": "Alt"})");
    REQUIRE(old.has_value());
    REQUIRE(old->theme == Pbox::EventTheme{});
}

TEST_CASE("the box keeps photos on the camera when told", "[settings]")
{
    const auto box = parseBoxSettings(R"({"keep_photos_on_camera":true})");
    REQUIRE(box.has_value());
    REQUIRE(box->keep_photos_on_camera);
    REQUIRE_FALSE(Pbox::BoxSettings{}.keep_photos_on_camera);
    const auto back = parseBoxSettings(toJson(*box));
    REQUIRE(back.has_value());
    REQUIRE(back->keep_photos_on_camera);
}

TEST_CASE("an event waits 15 seconds for the camera by default", "[settings]")
{
    REQUIRE(Pbox::EventSettings{}.capture_timeout == 15s);
}
