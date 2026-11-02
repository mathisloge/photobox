// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Settings/Validation.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;

namespace
{
// The field and message of every problem, so a test can compare them at once.
template <class Settings>
std::vector<std::pair<std::string, std::string>> problemsOf(const Settings &settings)
{
    std::vector<std::pair<std::string, std::string>> result;
    for (const auto &problem : Pbox::validate(settings))
    {
        result.emplace_back(problem.field, problem.message);
    }
    return result;
}
} // namespace

TEST_CASE("the default event is valid", "[settings][validation]")
{
    REQUIRE(Pbox::validate(Pbox::EventSettings{}).empty());
}

TEST_CASE("an event needs at least one session", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.sessions.clear();
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"sessions", "add at least one session"}});
}

TEST_CASE("session ids must be set and unique", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.sessions = {{.id = "", .name = "A"}, {.id = "single", .name = "B"}, {.id = "single", .name = "C"}};
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"sessions[0].id", "must not be empty"},
                                                             {"sessions[2].id", "'single' is used twice"}});
}

TEST_CASE("session names must be set", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.sessions = {{.id = "single", .name = ""}};
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"sessions[0].name", "must not be empty"}});
}

TEST_CASE("durations must not be negative", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.countdown = -1s;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"countdown", "must not be negative"}});
    // No countdown is fine, the box then takes the photo at once.
    event.countdown = 0s;
    REQUIRE(Pbox::validate(event).empty());
}

TEST_CASE("timeouts must be at least one second", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.preview_duration = 0s;
    event.download_duration = 0s;
    event.capture_timeout = 0s;
    event.camera_recovery_timeout = -5s;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"preview_duration", "must be at least 1 second"},
                                                             {"download_duration", "must be at least 1 second"},
                                                             {"capture_timeout", "must be at least 1 second"},
                                                             {"camera_recovery_timeout", "must be at least 1 second"}});
}

TEST_CASE("camera values use the curated ids", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.camera = {{"iso", "400"}, {"whitebalance", "Auto"}, {"autofocus", "1"}};
    REQUIRE(problemsOf(event) == std::vector<std::pair<std::string, std::string>>{
                                     {"camera.autofocus", "autofocus is an action and cannot be stored"},
                                     {"camera.whitebalance", "not a camera setting the box knows"}});
}

TEST_CASE("all problems are reported together", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.countdown = -1s;
    event.sessions = {{.id = "", .name = ""}};
    REQUIRE(Pbox::validate(event).size() == 3);
}

TEST_CASE("durations have sane upper limits", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.countdown = 61s;
    event.preview_duration = 2h;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"countdown", "must be at most 60 seconds"},
                                                             {"preview_duration", "must be at most 1 hour"}});
}

TEST_CASE("a date must be a real calendar date", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.date = std::chrono::year{2026} / std::chrono::February / 30;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"date", "must be a real calendar date"}});
}

TEST_CASE("a date must have a four-digit year", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.date = std::chrono::year{10000} / std::chrono::January / 1;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"date", "must be a real calendar date"}});
}

TEST_CASE("text must be UTF-8 so it can be saved", "[settings][validation]")
{
    Pbox::EventSettings event;
    event.name = "Bistro \xE9t\xE9";
    event.camera = {{"iso", "\xFF"}};
    REQUIRE(problemsOf(event) == std::vector<std::pair<std::string, std::string>>{
                                     {"name", "must be valid UTF-8 text"}, {"camera.iso", "must be valid UTF-8 text"}});
}

namespace
{
Pbox::EventSettings withCollage(Pbox::CollageSettings collage)
{
    Pbox::EventSettings event;
    event.sessions = {{.id = "duo", .name = "Collage", .collage = std::move(collage)}};
    return event;
}
} // namespace

TEST_CASE("a collage needs a template and slots", "[settings][validation][collage]")
{
    REQUIRE(
        problemsOf(withCollage({.template_file = {}, .slots = {}})) ==
        std::vector<std::pair<std::string, std::string>>{{"sessions[0].collage.template_file", "must not be empty"},
                                                         {"sessions[0].collage.slots", "add at least one photo slot"}});
}

TEST_CASE("collage slots must be set and unique", "[settings][validation][collage]")
{
    REQUIRE(problemsOf(withCollage({.template_file = "t.svg", .slots = {"a", ""}})) ==
            std::vector<std::pair<std::string, std::string>>{{"sessions[0].collage.slots[1]", "must not be empty"}});
    REQUIRE(problemsOf(withCollage({.template_file = "t.svg", .slots = {"a", "a"}})) ==
            std::vector<std::pair<std::string, std::string>>{{"sessions[0].collage.slots[1]", "'a' is used twice"}});
}

TEST_CASE("templates stay inside the event folder", "[settings][validation][collage]")
{
    for (const auto *file : {"/tmp/x.svg", "../x.svg", "templates/../../x.svg", ".", "templates/"})
    {
        REQUIRE(problemsOf(withCollage({.template_file = file, .slots = {"a"}})) ==
                std::vector<std::pair<std::string, std::string>>{
                    {"sessions[0].collage.template_file", "must be a file inside the event folder"}});
    }
    REQUIRE(Pbox::validate(withCollage({.template_file = "templates/wedding.svg", .slots = {"a"}})).empty());
}

TEST_CASE("collage timings must be at least one second", "[settings][validation][collage]")
{
    Pbox::EventSettings event;
    event.shot_preview_duration = 0s;
    event.next_shot_timeout = 0s;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"shot_preview_duration", "must be at least 1 second"},
                                                             {"next_shot_timeout", "must be at least 1 second"}});
}

TEST_CASE("collage text must be UTF-8 so it can be saved", "[settings][validation][collage]")
{
    REQUIRE(problemsOf(withCollage({.template_file = "t\xFF.svg", .slots = {"a", "b\xFF"}})) ==
            std::vector<std::pair<std::string, std::string>>{
                {"sessions[0].collage.template_file", "must be valid UTF-8 text"},
                {"sessions[0].collage.slots[1]", "must be valid UTF-8 text"}});
}

TEST_CASE("copies are limited", "[settings][validation][print]")
{
    for (const int copies : {0, 11})
    {
        Pbox::EventSettings event;
        event.sessions.front().max_copies = copies;
        REQUIRE(problemsOf(event) == std::vector<std::pair<std::string, std::string>>{
                                         {"sessions[0].max_copies", "must be between 1 and 10"}});
    }
}

TEST_CASE("the print confirm delay is checked", "[settings][validation][print]")
{
    Pbox::EventSettings event;
    event.print_confirm_delay = 0s;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"print_confirm_delay", "must be at least 1 second"}});
    event.print_confirm_delay = 61s;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"print_confirm_delay", "must be at most 60 seconds"}});
}

TEST_CASE("a printer needs a destination", "[settings][validation][print]")
{
    REQUIRE(Pbox::validate(Pbox::BoxSettings{}).empty());
    REQUIRE(Pbox::validate(
                Pbox::BoxSettings{.printer = Pbox::PrinterSettings{.destination = "ipp://drucker.local/ipp/print",
                                                                   .options = {{"media", "4x6"}}}})
                .empty());
    const Pbox::BoxSettings box{.printer = Pbox::PrinterSettings{.destination = "", .options = {{"", "x"}}}};
    REQUIRE(problemsOf(box) ==
            std::vector<std::pair<std::string, std::string>>{{"printer.destination", "must not be empty"},
                                                             {"printer.options", "option names must not be empty"}});
}

namespace
{
Pbox::BoxSettings withTargets(std::vector<Pbox::StorageTargetSettings> targets)
{
    return {.storage = std::move(targets)};
}

Pbox::WebDavSettings webdav(std::string url = "https://cloud.example.org/dav")
{
    return {.url = std::move(url), .user = "anna", .password = "secret"};
}
} // namespace

TEST_CASE("a storage target needs an id and one kind", "[settings][validation][storage]")
{
    REQUIRE(Pbox::validate(withTargets({{.id = "cloud", .webdav = webdav()}})).empty());
    REQUIRE(problemsOf(withTargets({{.id = "", .webdav = webdav()}})) ==
            std::vector<std::pair<std::string, std::string>>{{"storage[0].id", "must not be empty"}});
    REQUIRE(problemsOf(withTargets({{.id = "Cloud 1", .webdav = webdav()}})) ==
            std::vector<std::pair<std::string, std::string>>{{"storage[0].id", "may only use a-z, 0-9, - and _"}});
    REQUIRE(problemsOf(withTargets({{.id = "cloud", .webdav = webdav()}, {.id = "cloud", .webdav = webdav()}})) ==
            std::vector<std::pair<std::string, std::string>>{{"storage[1].id", "'cloud' is used twice"}});
    REQUIRE(
        problemsOf(withTargets({{.id = "cloud"}})) ==
        std::vector<std::pair<std::string, std::string>>{{"storage[0]", "choose a kind of target, such as webdav"}});
}

TEST_CASE("a WebDAV target needs its address and login", "[settings][validation][storage]")
{
    REQUIRE(problemsOf(withTargets({{.id = "cloud", .webdav = webdav("cloud.example.org")}})) ==
            std::vector<std::pair<std::string, std::string>>{
                {"storage[0].webdav.url", "must start with https:// or http://"}});
    REQUIRE(problemsOf(withTargets({{.id = "cloud", .webdav = webdav("https://")}})) ==
            std::vector<std::pair<std::string, std::string>>{{"storage[0].webdav.url", "must name a server"}});
    REQUIRE(problemsOf(withTargets(
                {{.id = "cloud", .webdav = Pbox::WebDavSettings{.url = "http://nas", .user = "", .password = ""}}})) ==
            std::vector<std::pair<std::string, std::string>>{{"storage[0].webdav.user", "must not be empty"},
                                                             {"storage[0].webdav.password", "must not be empty"}});
}

TEST_CASE("an ESPHome device needs an id and an address", "[settings][validation][esphome]")
{
    const auto device = [](std::string id, std::string url) {
        return Pbox::EspHomeSettings{.id = std::move(id), .kind = Pbox::EspHomeKind::Buzzer, .url = std::move(url)};
    };
    REQUIRE(Pbox::validate(Pbox::BoxSettings{.esphome = {device("button-1", "http://photobox.local")}}).empty());
    REQUIRE(problemsOf(Pbox::BoxSettings{.esphome = {device("", "http://photobox.local")}}) ==
            std::vector<std::pair<std::string, std::string>>{{"esphome[0].id", "must not be empty"}});
    REQUIRE(problemsOf(Pbox::BoxSettings{.esphome = {device("Knopf 1", "http://photobox.local")}}) ==
            std::vector<std::pair<std::string, std::string>>{{"esphome[0].id", "may only use a-z, 0-9, - and _"}});
    REQUIRE(problemsOf(Pbox::BoxSettings{
                .esphome = {device("button-1", "http://a.local"), device("button-1", "http://b.local")}}) ==
            std::vector<std::pair<std::string, std::string>>{{"esphome[1].id", "'button-1' is used twice"}});
    REQUIRE(problemsOf(Pbox::BoxSettings{.esphome = {device("button-1", "photobox.local")}}) ==
            std::vector<std::pair<std::string, std::string>>{{"esphome[0].url", "must start with http://"}});
    // The device only speaks http, and the client takes no user name or query.
    REQUIRE(problemsOf(Pbox::BoxSettings{.esphome = {device("button-1", "https://photobox.local")}}) ==
            std::vector<std::pair<std::string, std::string>>{{"esphome[0].url", "must start with http://"}});
    REQUIRE(problemsOf(Pbox::BoxSettings{.esphome = {device("button-1", "http://\xff.local")}}) ==
            std::vector<std::pair<std::string, std::string>>{{"esphome[0].url", "must be valid UTF-8 text"}});
    REQUIRE(problemsOf(Pbox::BoxSettings{.esphome = {device("button-1", "http://anna@photobox.local")}}) ==
            std::vector<std::pair<std::string, std::string>>{
                {"esphome[0].url", "must be http:// and a name or IPv4 address, with no user name or query"}});
}

TEST_CASE("a host with a space or a backslash is refused", "[settings][validation][storage]")
{
    const auto url_problem = [](std::string url) {
        return problemsOf(withTargets({{.id = "cloud", .webdav = webdav(std::move(url))}}));
    };
    const std::vector<std::pair<std::string, std::string>> refused{
        {"storage[0].webdav.url", "must be a valid address, with no spaces, umlauts, user name or query"}};
    REQUIRE(url_problem("https://clo ud/dav") == refused);
    REQUIRE(url_problem("https://clo\\ud/dav") == refused);
    REQUIRE(url_problem("https://anna:geheim@cloud/dav") == refused);
    REQUIRE(url_problem("https://cloud/dav/Grüße") == refused);
    REQUIRE(url_problem("https://cloud/dav/Gr%C3%BC%C3%9Fe").empty());
    const auto device = [](std::string url) {
        return Pbox::EspHomeSettings{.id = "a", .kind = Pbox::EspHomeKind::Buzzer, .url = std::move(url)};
    };
    REQUIRE(problemsOf(Pbox::BoxSettings{.esphome = {device("http://clo ud")}}) ==
            std::vector<std::pair<std::string, std::string>>{
                {"esphome[0].url", "must be http:// and a name or IPv4 address, with no user name or query"}});
}

TEST_CASE("a CA file stays inside the data folder", "[settings][validation][storage]")
{
    const auto ca_problem = [](std::filesystem::path file) {
        auto settings = webdav();
        settings.ca_file = std::move(file);
        return problemsOf(withTargets({{.id = "cloud", .webdav = std::move(settings)}}));
    };
    REQUIRE(ca_problem("certificates/nas.pem").empty());
    const std::vector<std::pair<std::string, std::string>> refused{
        {"storage[0].webdav.ca_file", "must be a file inside the data folder"}};
    REQUIRE(ca_problem("/etc/ssl/nas.pem") == refused);
    REQUIRE(ca_problem("../nas.pem") == refused);
    REQUIRE(ca_problem("") == refused);
}

TEST_CASE("a buzzer belongs to one session", "[settings][validation][esphome]")
{
    Pbox::EventSettings event;
    event.sessions = {{.id = "a", .name = "A", .triggers = {"button-1"}},
                      {.id = "b", .name = "B", .triggers = {"button-1", ""}}};
    REQUIRE(problemsOf(event) == std::vector<std::pair<std::string, std::string>>{
                                     {"sessions[1].triggers[0]", "'button-1' already starts another session"},
                                     {"sessions[1].triggers[1]", "must not be empty"}});
}

TEST_CASE("a trigger listed twice says so", "[settings][validation][esphome]")
{
    Pbox::EventSettings event;
    event.sessions = {{.id = "a", .name = "A", .triggers = {"button-1", "button-1"}}};
    REQUIRE(problemsOf(event) == std::vector<std::pair<std::string, std::string>>{
                                     {"sessions[0].triggers[1]", "'button-1' is listed twice"}});
}

namespace
{
Pbox::BoxSettings withWifi(std::string ssid, std::string password)
{
    return Pbox::BoxSettings{.wifi = Pbox::WifiSettings{.ssid = std::move(ssid), .password = std::move(password)}};
}

Pbox::BoxSettings withDownload(std::string address, int port = 8080)
{
    return Pbox::BoxSettings{.phone_download =
                                 Pbox::PhoneDownloadSettings{.address = std::move(address), .port = port}};
}
} // namespace

TEST_CASE("a Wi-Fi needs a name", "[settings][validation][phone]")
{
    REQUIRE(problemsOf(withWifi("", "")) ==
            std::vector<std::pair<std::string, std::string>>{{"wifi.ssid", "must not be empty"}});
    REQUIRE(problemsOf(withWifi(std::string(33, 'x'), "")) ==
            std::vector<std::pair<std::string, std::string>>{{"wifi.ssid", "may be at most 32 bytes long"}});
    REQUIRE(Pbox::validate(withWifi(std::string(32, 'x'), "")).empty());
    // The limit counts bytes, as Wi-Fi does, so 16 umlauts fit and 17 do not.
    std::string umlauts;
    for (int i = 0; i < 16; ++i)
    {
        umlauts += "ä";
    }
    REQUIRE(Pbox::validate(withWifi(umlauts, "")).empty());
    REQUIRE(problemsOf(withWifi(umlauts + "ä", "")) ==
            std::vector<std::pair<std::string, std::string>>{{"wifi.ssid", "may be at most 32 bytes long"}});
}

TEST_CASE("a Wi-Fi password fits WPA", "[settings][validation][phone]")
{
    REQUIRE(problemsOf(withWifi("Photobox", "kurz")) ==
            std::vector<std::pair<std::string, std::string>>{
                {"wifi.password", "must be empty or 8 to 63 characters long"}});
    REQUIRE(problemsOf(withWifi("Photobox", std::string(64, 'x'))) ==
            std::vector<std::pair<std::string, std::string>>{
                {"wifi.password", "must be empty or 8 to 63 characters long"}});
    REQUIRE(Pbox::validate(withWifi("Photobox", "")).empty());
    REQUIRE(Pbox::validate(withWifi("Photobox", "geheim12")).empty());
    REQUIRE(Pbox::validate(withWifi("Photobox", std::string(63, 'x'))).empty());
    // A 64 digit hex key is a raw key, not a passphrase, and the join code cannot carry it.
    REQUIRE(problemsOf(withWifi("Photobox", std::string(64, 'a'))) ==
            std::vector<std::pair<std::string, std::string>>{
                {"wifi.password", "must be empty or 8 to 63 characters long"}});
    REQUIRE(
        problemsOf(withWifi("Photobox", "geheimäöü")) ==
        std::vector<std::pair<std::string, std::string>>{{"wifi.password", "may only use printable ASCII characters"}});
}

TEST_CASE("the download address is plain http without a path", "[settings][validation][phone]")
{
    REQUIRE(problemsOf(withDownload("https://box")) ==
            std::vector<std::pair<std::string, std::string>>{{"phone_download.address", "must start with http://"}});
    REQUIRE(problemsOf(withDownload("box:8080")) ==
            std::vector<std::pair<std::string, std::string>>{{"phone_download.address", "must start with http://"}});
    REQUIRE(problemsOf(withDownload("http://box/fotos")) ==
            std::vector<std::pair<std::string, std::string>>{
                {"phone_download.address", "must not have a path or a trailing /"}});
    REQUIRE(problemsOf(withDownload("http://box:8080/")) ==
            std::vector<std::pair<std::string, std::string>>{
                {"phone_download.address", "must not have a path or a trailing /"}});
    REQUIRE(problemsOf(withDownload("http://[::1]:8080")) ==
            std::vector<std::pair<std::string, std::string>>{
                {"phone_download.address", "must be http:// and a name or IPv4 address, with no user name or query"}});
    REQUIRE(problemsOf(withDownload("http://box?x")) ==
            std::vector<std::pair<std::string, std::string>>{
                {"phone_download.address", "must be http:// and a name or IPv4 address, with no user name or query"}});
    REQUIRE(Pbox::validate(withDownload("http://192.168.4.1:8080")).empty());
    REQUIRE(Pbox::validate(withDownload("http://photobox")).empty());
}

TEST_CASE("the download port is a real port", "[settings][validation][phone]")
{
    REQUIRE(problemsOf(withDownload("http://box", 0)) ==
            std::vector<std::pair<std::string, std::string>>{{"phone_download.port", "must be between 1 and 65535"}});
    REQUIRE(problemsOf(withDownload("http://box", 70000)) ==
            std::vector<std::pair<std::string, std::string>>{{"phone_download.port", "must be between 1 and 65535"}});
    REQUIRE(Pbox::validate(withDownload("http://box", 1)).empty());
    REQUIRE(Pbox::validate(withDownload("http://box", 65535)).empty());
}

TEST_CASE("a trigger names a device id", "[settings][validation][esphome]")
{
    Pbox::EventSettings event;
    event.sessions = {{.id = "a", .name = "A", .triggers = {"Button-1"}}};
    REQUIRE(problemsOf(event) == std::vector<std::pair<std::string, std::string>>{
                                     {"sessions[0].triggers[0]", "may only use a-z, 0-9, - and _"}});
}

TEST_CASE("the admin PIN is digits", "[settings][validation][admin]")
{
    for (const std::string pin : {"12a4", "123", "123456789"})
    {
        CAPTURE(pin);
        REQUIRE(problemsOf(Pbox::BoxSettings{.admin_pin = pin}) ==
                std::vector<std::pair<std::string, std::string>>{{"admin_pin", "must be empty or 4 to 8 digits"}});
    }
    REQUIRE(Pbox::validate(Pbox::BoxSettings{.admin_pin = ""}).empty());
    REQUIRE(Pbox::validate(Pbox::BoxSettings{.admin_pin = "1234"}).empty());
    REQUIRE(Pbox::validate(Pbox::BoxSettings{.admin_pin = "12345678"}).empty());
}

TEST_CASE("a title font stays inside the event folder", "[settings][validation]")
{
    const auto font_problem = [](std::filesystem::path file) {
        Pbox::EventSettings event;
        event.theme.title_font = std::move(file);
        return problemsOf(event);
    };
    REQUIRE(font_problem("fonts/schoen.ttf").empty());
    const std::vector<std::pair<std::string, std::string>> refused{
        {"theme.title_font", "must be a file inside the event folder"}};
    REQUIRE(font_problem("/x.ttf") == refused);
    REQUIRE(font_problem("../x.ttf") == refused);
}
