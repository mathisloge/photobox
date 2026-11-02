// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
#include <Pbox/Settings/PhotoboxConfig.hpp>
#include <Pbox/Settings/SettingsStore.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>
#include <unistd.h>

using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace
{
constexpr auto kNewYear = std::chrono::year{2026} / std::chrono::December / 31;
constexpr auto kSpring = std::chrono::year{2026} / std::chrono::April / 1;

std::string contentOf(const fs::path &file)
{
    std::ifstream stream{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, {}};
}

void writeText(const fs::path &file, std::string_view text)
{
    std::ofstream{file, std::ios::binary} << text;
}

fs::path eventFile(const Pbox::Testing::TempDir &dir, std::string_view id)
{
    return dir.path() / "events" / id / "event.json";
}

bool runningAsRoot()
{
    return geteuid() == 0;
}
} // namespace

TEST_CASE("a fresh folder gets box settings and a first event", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(fs::is_regular_file(dir.path() / "box.json"));
    REQUIRE(fs::is_regular_file(eventFile(dir, "mein-event")));
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(store.box().current_event == "mein-event");
    REQUIRE(store.problems().empty());
    REQUIRE(store.event() == Pbox::EventSettings{});
    REQUIRE(store.eventFolder() == dir.path() / "events" / "mein-event");
}

TEST_CASE("settings survive reopening", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        Pbox::SettingsStore store{dir.path()};
        auto event = store.event();
        event.countdown = 7s;
        REQUIRE(store.saveEvent(event).has_value());
        auto box = store.box();
        box.developer_mode = true;
        REQUIRE(store.saveBox(box).has_value());
    }
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.event().countdown == 7s);
    REQUIRE(store.box().developer_mode);
    REQUIRE(store.problems().empty());
}

TEST_CASE("a broken box file is reported and kept", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        Pbox::SettingsStore store{dir.path()};
        auto event = store.event();
        event.countdown = 5s;
        REQUIRE(store.saveEvent(event).has_value());
    }
    const std::string broken = "{\"current_event\": \"mein-event\",";
    writeText(dir.path() / "box.json", broken);

    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.problems().front().file == "box.json");
    REQUIRE(store.problems().front().line.has_value());
    REQUIRE(contentOf(dir.path() / "box.json") == broken);
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(store.event().countdown == 5s);
}

TEST_CASE("an invalid box file is reported and kept", "[settings][store][print]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    const std::string invalid = R"({"current_event": "mein-event", "printer": {"destination": "", "options": {}}})";
    writeText(dir.path() / "box.json", invalid);

    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.problems().front().file == "box.json");
    REQUIRE(store.problems().front().field == "printer.destination");
    REQUIRE_FALSE(store.box().printer.has_value());
    REQUIRE(contentOf(dir.path() / "box.json") == invalid);
}

TEST_CASE("a broken event file is reported, kept and replaced by defaults", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    const std::string broken = R"({"countdown": "x"})";
    writeText(eventFile(dir, "mein-event"), broken);
    const auto box_before = contentOf(dir.path() / "box.json");

    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.problems().front().file == fs::path{"events/mein-event/event.json"});
    REQUIRE(store.problems().front().field == "countdown");
    REQUIRE(store.event() == Pbox::EventSettings{});
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(contentOf(eventFile(dir, "mein-event")) == broken);
    REQUIRE(contentOf(dir.path() / "box.json") == box_before);
}

TEST_CASE("an invalid event is reported like a broken one", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(eventFile(dir, "mein-event"), R"({"sessions":[{"id":"a","name":"A"},{"id":"a","name":"B"}]})");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.problems().front().field == "sessions[1].id");
    REQUIRE(store.event() == Pbox::EventSettings{});
}

TEST_CASE("a missing current event falls back to another event", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        Pbox::SettingsStore store{dir.path()};
        REQUIRE(store.createEvent("Frühling", kSpring).has_value());
        REQUIRE(store.createEvent("Silvester", kNewYear).has_value());
    }
    writeText(dir.path() / "box.json", R"({"current_event": "gone"})");

    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.problems().front().file == "box.json");
    REQUIRE(store.problems().front().field == "current_event");
    REQUIRE(store.problems().front().message.contains("gone"));
    REQUIRE(store.currentEventId() == "2026-12-31-silvester");
}

TEST_CASE("an event name that leaves the events folder is refused", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(dir.path() / "box.json", R"({"current_event": "../.."})");
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE_FALSE(store.switchEvent("../mein-event").has_value());
    REQUIRE(store.currentEventId() == "mein-event");
}

TEST_CASE("saving an invalid event changes nothing", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    const auto file_before = contentOf(eventFile(dir, "mein-event"));
    auto event = store.event();
    event.sessions.clear();
    const auto saved = store.saveEvent(event);
    REQUIRE_FALSE(saved.has_value());
    REQUIRE(saved.error().front().field == "sessions");
    REQUIRE(saved.error().front().file == fs::path{"events/mein-event/event.json"});
    REQUIRE(store.event() == Pbox::EventSettings{});
    REQUIRE(contentOf(eventFile(dir, "mein-event")) == file_before);
}

TEST_CASE("a failed save keeps the old settings", "[settings][store]")
{
    if (runningAsRoot())
    {
        SKIP("root ignores file permissions");
    }
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    fs::permissions(store.eventFolder(), fs::perms::owner_read | fs::perms::owner_exec);
    auto event = store.event();
    event.countdown = 9s;
    const auto saved = store.saveEvent(event);
    REQUIRE_FALSE(saved.has_value());
    REQUIRE_FALSE(saved.error().front().message.empty());
    REQUIRE(store.event().countdown == 3s);
}

TEST_CASE("a new event copies the sessions but not the camera values", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    auto event = store.event();
    event.countdown = 5s;
    event.sessions = {{.id = "a", .name = "A", .color = {0x112233}}, {.id = "b", .name = "B", .color = {0x445566}}};
    event.camera = {{"iso", "400"}};
    REQUIRE(store.saveEvent(event).has_value());

    const auto id = store.createEvent("Party", kNewYear).value();
    REQUIRE(id == "2026-12-31-party");
    REQUIRE(store.currentEventId() == id);
    REQUIRE(store.event().name == "Party");
    REQUIRE(store.event().date == kNewYear);
    REQUIRE(store.event().sessions == event.sessions);
    REQUIRE(store.event().countdown == 5s);
    REQUIRE(store.event().camera.empty());
    REQUIRE(contentOf(dir.path() / "box.json").contains("2026-12-31-party"));
    REQUIRE(Pbox::SettingsStore{dir.path()}.event() == store.event());
}

TEST_CASE("two events with the same name get different folders", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Party", {}).value() == "party");
    REQUIRE(store.createEvent("Party", {}).value() == "party-2");
    REQUIRE(fs::is_directory(dir.path() / "events" / "party"));
    REQUIRE(fs::is_directory(dir.path() / "events" / "party-2"));
}

TEST_CASE("switching events loads the other event", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Party", {}).has_value());
    const auto switched = store.switchEvent("mein-event");
    REQUIRE(switched.has_value());
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(store.event().name == "Mein Event");
    REQUIRE(Pbox::SettingsStore{dir.path()}.currentEventId() == "mein-event");
}

TEST_CASE("switching to an unknown or broken event changes nothing", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Party", {}).has_value());
    REQUIRE(store.switchEvent("mein-event").has_value());
    writeText(eventFile(dir, "party"), "{");

    const auto unknown = store.switchEvent("nope");
    REQUIRE_FALSE(unknown.has_value());
    REQUIRE(unknown.error().front().message.contains("nope"));
    const auto broken = store.switchEvent("party");
    REQUIRE_FALSE(broken.has_value());
    REQUIRE(broken.error().front().line.has_value());
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(Pbox::SettingsStore{dir.path()}.currentEventId() == "mein-event");
}

TEST_CASE("events are listed newest first and unreadable ones are marked", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Frühling", kSpring).has_value());
    REQUIRE(store.createEvent("Silvester", kNewYear).has_value());
    REQUIRE(store.createEvent("Ohne Datum", {}).has_value());
    writeText(eventFile(dir, "ohne-datum"), "not json");

    const auto events = store.events();
    REQUIRE(events.size() == 4);
    REQUIRE(events[0].id == "2026-12-31-silvester");
    REQUIRE(events[0].name == "Silvester");
    REQUIRE(events[0].date == kNewYear);
    REQUIRE(events[1].id == "2026-04-01-fruehling");
    // Undated events come last, sorted by id.
    REQUIRE(events[2].id == "mein-event");
    REQUIRE(events[2].readable);
    REQUIRE(events[3].id == "ohne-datum");
    REQUIRE_FALSE(events[3].readable);
    REQUIRE(events[3].name == "ohne-datum");
}

TEST_CASE("names keep their umlauts and emoji in the file", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    const auto id = store.createEvent("Grüße 🎉", {}).value();
    REQUIRE(id == "gruesse");
    REQUIRE(Pbox::SettingsStore{dir.path()}.event().name == "Grüße 🎉");
}

TEST_CASE("a leftover temp file from a crash is ignored", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(dir.path() / "box.json.tmp", "{\"current_event\": \"half");
    writeText(dir.path() / "events" / "mein-event" / "event.json.tmp", "{");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().empty());
    REQUIRE(store.events().size() == 1);
}

TEST_CASE("a folder where the event file belongs is a problem, not a crash", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        Pbox::SettingsStore store{dir.path()};
        REQUIRE(store.createEvent("Party", {}).has_value());
    }
    fs::create_directories(dir.path() / "events" / "broken" / "event.json");
    fs::remove(eventFile(dir, "party"));
    fs::create_directory(eventFile(dir, "party"));

    const Pbox::SettingsStore store{dir.path()};
    REQUIRE_FALSE(store.problems().empty());
    // Something is there, so it is a broken event that stays current until it is fixed.
    REQUIRE(store.currentEventId() == "party");
    REQUIRE(store.event() == Pbox::EventSettings{});
    const auto events = store.events();
    REQUIRE(events.size() == 3);
    REQUIRE(std::ranges::count(events, false, &Pbox::EventSummary::readable) == 2);
}

TEST_CASE("a broken box file and no usable event write nothing", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    const std::string broken_box = "{";
    const std::string broken_event = "{\"countdown\": true}";
    writeText(dir.path() / "box.json", broken_box);
    writeText(eventFile(dir, "mein-event"), broken_event);

    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.event() == Pbox::EventSettings{});
    // The id is free, so a later save cannot land in the broken folder.
    REQUIRE(store.currentEventId() == "mein-event-2");
    REQUIRE_FALSE(fs::exists(dir.path() / "events" / "mein-event-2"));
    REQUIRE(contentOf(dir.path() / "box.json") == broken_box);
    REQUIRE(contentOf(eventFile(dir, "mein-event")) == broken_event);
}

TEST_CASE("a box file without an event is pointed out", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(dir.path() / "box.json", R"({"developer_mode": true})");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.problems().front().field == "current_event");
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(store.box().developer_mode);
}

TEST_CASE("a lost box file is recreated for the existing event", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        Pbox::SettingsStore store{dir.path()};
        REQUIRE(store.createEvent("Party", kNewYear).has_value());
    }
    fs::remove(dir.path() / "box.json");
    {
        const Pbox::SettingsStore store{dir.path()};
        REQUIRE(store.problems().empty());
        REQUIRE(store.currentEventId() == "2026-12-31-party");
    }
    REQUIRE(contentOf(dir.path() / "box.json").contains("2026-12-31-party"));
}

TEST_CASE("switching to an invalid event changes nothing", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Party", {}).has_value());
    REQUIRE(store.switchEvent("mein-event").has_value());
    writeText(eventFile(dir, "party"), R"({"sessions": []})");
    const auto switched = store.switchEvent("party");
    REQUIRE_FALSE(switched.has_value());
    REQUIRE(switched.error().front().field == "sessions");
    REQUIRE(store.currentEventId() == "mein-event");
}

TEST_CASE("saving forgets the problem it fixed", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(eventFile(dir, "mein-event"), R"({"countdown": "x"})");
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.problems().size() == 1);
    REQUIRE(store.saveEvent(Pbox::EventSettings{}, Pbox::BrokenFile::Replace).has_value());
    REQUIRE(store.problems().empty());
    REQUIRE_FALSE(store.eventBroken());
}

TEST_CASE("a broken event file is kept until it is replaced on purpose", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    const std::string hand_made = R"({"name": "Fest", "countdown": "x"})";
    writeText(eventFile(dir, "mein-event"), hand_made);
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.eventBroken());
    // The defaults shown for it must not replace the hand-made file.
    const auto saved = store.saveEvent(Pbox::EventSettings{});
    REQUIRE_FALSE(saved.has_value());
    REQUIRE(saved.error().front().file == fs::path{"events/mein-event/event.json"});
    REQUIRE(contentOf(eventFile(dir, "mein-event")) == hand_made);
}

TEST_CASE("a box file with mistakes still asks for its PIN", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "box.json", R"({"admin_pin": "2468", "phone_download": {"address": "ftp://x"}})");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    // It goes into the defaults the box runs on, so replacing the file keeps it.
    REQUIRE(store.box().admin_pin == "2468");
    REQUIRE(store.menuPin() == std::optional<std::string>{"2468"});
}

TEST_CASE("replacing a broken box file keeps its PIN", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "box.json", R"({"admin_pin": "2468", "phone_download": {"address": "ftp://x"}})");
    {
        Pbox::SettingsStore store{dir.path()};
        REQUIRE(store.createEvent("Party", {}, Pbox::BrokenFile::Replace).has_value());
    }
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE_FALSE(store.boxBroken());
    REQUIRE(store.menuPin() == std::optional<std::string>{"2468"});
}

TEST_CASE("a box file with an unknown key still asks for its PIN", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "box.json", R"({"admin_pin": "2468", "colour": "red"})");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    REQUIRE(store.menuPin() == std::optional<std::string>{"2468"});
}

TEST_CASE("a box file that is a folder keeps the menu shut", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    // A folder where box.json should be is there, but it gives no text and so no PIN.
    fs::create_directories(dir.path() / "box.json");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    REQUIRE_FALSE(store.menuPin().has_value());
}

TEST_CASE("a PIN the pad cannot type keeps the menu shut", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "box.json", R"({"admin_pin": "24a8"})");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    REQUIRE_FALSE(store.menuPin().has_value());
}

TEST_CASE("a box file that cannot be read keeps the menu shut", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "box.json", R"({"admin_pin": "2468",)");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    REQUIRE_FALSE(store.menuPin().has_value());
}

TEST_CASE("a box file that loads gives its own PIN", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    writeText(dir.path() / "box.json", R"({"admin_pin": "2468"})");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.menuPin() == std::optional<std::string>{"2468"});
}

TEST_CASE("a broken box file is made private too", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    const auto file = dir.path() / "box.json";
    writeText(file, R"({"wifi": {"ssid": "", "password": "geheim12"}})");
    fs::permissions(file,
                    fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read);
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    REQUIRE((fs::status(file).permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
}

TEST_CASE("a failed box write removes only the half-created event", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    writeText(store.eventFolder() / "photo.jpg", "a guest photo");
    // A folder where box.json belongs makes the final write fail.
    fs::remove(dir.path() / "box.json");
    fs::create_directory(dir.path() / "box.json");

    REQUIRE_FALSE(store.createEvent("Party", {}).has_value());
    REQUIRE_FALSE(fs::exists(dir.path() / "events" / "party"));
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(contentOf(dir.path() / "events" / "mein-event" / "photo.jpg") == "a guest photo");
}

TEST_CASE("an invalid new event is refused before anything is written", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    const auto created = store.createEvent("Party", std::chrono::year{2026} / std::chrono::February / 30);
    REQUIRE_FALSE(created.has_value());
    REQUIRE(created.error().front().field == "date");
    REQUIRE(store.events().size() == 1);
    REQUIRE(store.currentEventId() == "mein-event");
}

TEST_CASE("a folder that cannot be checked is never taken as free", "[settings][store]")
{
    if (runningAsRoot())
    {
        SKIP("root ignores file permissions");
    }
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Party", {}).has_value());
    writeText(dir.path() / "events" / "party" / "photo.jpg", "a guest photo");
    // Without the search permission, nothing inside events/ can be checked.
    fs::permissions(dir.path() / "events", fs::perms::owner_read | fs::perms::owner_write);
    REQUIRE_FALSE(store.createEvent("Party", {}).has_value());
    fs::permissions(dir.path() / "events", fs::perms::owner_all);
    REQUIRE(contentOf(dir.path() / "events" / "party" / "photo.jpg") == "a guest photo");
    REQUIRE(store.currentEventId() == "party");
}

TEST_CASE("an over-long event name in box.json falls back to another event", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(dir.path() / "box.json", "{\"current_event\": \"" + std::string(300, 'x') + "\"}");
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.currentEventId() == "mein-event");
    REQUIRE(store.problems().size() == 1);
}

TEST_CASE("a broken box.json is kept until replaced on purpose", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    const std::string broken = "{\"current_event\": \"x\",";
    writeText(dir.path() / "box.json", broken);
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    const Pbox::SettingsProblem kept{
        .file = "box.json",
        .line = std::nullopt,
        .field = {},
        .message = "has mistakes or could not be read, and is kept until it is replaced on purpose"};

    const auto saved = store.saveBox(Pbox::BoxSettings{});
    REQUIRE_FALSE(saved.has_value());
    REQUIRE(saved.error() == std::vector{kept});
    REQUIRE(contentOf(dir.path() / "box.json") == broken);
    const auto switched = store.switchEvent("mein-event");
    REQUIRE_FALSE(switched.has_value());
    REQUIRE(switched.error() == std::vector{kept});
    const auto created = store.createEvent("Party", {});
    REQUIRE_FALSE(created.has_value());
    REQUIRE(created.error() == std::vector{kept});
    REQUIRE(contentOf(dir.path() / "box.json") == broken);

    REQUIRE(store.saveBox(Pbox::BoxSettings{}, Pbox::BrokenFile::Replace).has_value());
    REQUIRE_FALSE(store.boxBroken());
    REQUIRE(contentOf(dir.path() / "box.json") != broken);
    REQUIRE(store.createEvent("Party", {}).has_value());
}

TEST_CASE("an event switch may replace a broken box.json on purpose", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(dir.path() / "box.json", "{");
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    REQUIRE(store.switchEvent("mein-event", Pbox::BrokenFile::Replace).has_value());
    REQUIRE_FALSE(store.boxBroken());
    REQUIRE(Pbox::SettingsStore{dir.path()}.currentEventId() == "mein-event");
}

TEST_CASE("an invalid box.json counts as broken", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    // It reads fine, but saving over it would drop its valid fields.
    writeText(dir.path() / "box.json", R"({"current_event": "mein-event", "developer_mode": true, "admin_pin": "1"})");
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.boxBroken());
    REQUIRE_FALSE(store.saveBox(Pbox::BoxSettings{}).has_value());
}

TEST_CASE("replacing a broken box.json writes the event it names", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(dir.path() / "box.json", "{");
    writeText(eventFile(dir, "mein-event"), "{\"countdown\": true}");
    Pbox::SettingsStore store{dir.path()};
    // No usable event, so the box runs on one that only exists in memory.
    REQUIRE(store.currentEventId() == "mein-event-2");
    REQUIRE(store.saveBox(store.box(), Pbox::BrokenFile::Replace).has_value());
    REQUIRE(fs::is_regular_file(eventFile(dir, "mein-event-2")));
    const Pbox::SettingsStore reopened{dir.path()};
    REQUIRE(reopened.currentEventId() == "mein-event-2");
}

TEST_CASE("an old box.json is made private", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    fs::permissions(dir.path() / "box.json",
                    fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read);
    const Pbox::SettingsStore store{dir.path()};
    REQUIRE(fs::status(dir.path() / "box.json").permissions() == (fs::perms::owner_read | fs::perms::owner_write));
}

TEST_CASE("a failed box write names box.json", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    fs::remove(dir.path() / "box.json");
    fs::create_directory(dir.path() / "box.json");
    const auto created = store.createEvent("Party", {});
    REQUIRE_FALSE(created.has_value());
    REQUIRE(created.error().front().file == "box.json");
}

TEST_CASE("a new event may replace a broken box.json on purpose", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    {
        const Pbox::SettingsStore store{dir.path()};
    }
    writeText(dir.path() / "box.json", "{");
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Party", {}, Pbox::BrokenFile::Replace).has_value());
    REQUIRE_FALSE(store.boxBroken());
    REQUIRE(store.switchEvent("mein-event").has_value());
}

TEST_CASE("saving the box checks it first", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    const auto before = contentOf(dir.path() / "box.json");
    auto box = store.box();
    box.admin_pin = "x";
    const auto saved = store.saveBox(box);
    REQUIRE_FALSE(saved.has_value());
    REQUIRE(saved.error().front().field == "admin_pin");
    REQUIRE(saved.error().front().file == "box.json");
    REQUIRE(contentOf(dir.path() / "box.json") == before);
}

TEST_CASE("box.json is private", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    // It holds passwords, so only the user running the box may read it, from the first start on.
    REQUIRE(fs::status(dir.path() / "box.json").permissions() == (fs::perms::owner_read | fs::perms::owner_write));
    REQUIRE(store.saveBox(store.box()).has_value());
    REQUIRE(fs::status(dir.path() / "box.json").permissions() == (fs::perms::owner_read | fs::perms::owner_write));
}

TEST_CASE("a disk error saving the box is a problem, not a throw", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    // A folder where box.json belongs makes the write fail.
    fs::remove(dir.path() / "box.json");
    fs::create_directory(dir.path() / "box.json");
    const auto saved = store.saveBox(store.box());
    REQUIRE_FALSE(saved.has_value());
    REQUIRE(saved.error().front().file == "box.json");
}

TEST_CASE("a new event keeps working collages and its look", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    auto event = store.event();
    event.sessions.front().collage = Pbox::CollageSettings{.template_file = "templates/a.svg", .slots = {"a"}};
    event.theme.title_font = "fonts/schoen.ttf";
    REQUIRE(store.saveEvent(event, Pbox::BrokenFile::Keep).has_value());
    const auto from = store.eventFolder();
    fs::create_directories(from / "templates");
    fs::create_directories(from / "fonts");
    writeText(
        from / "templates" / "a.svg",
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="10mm" height="10mm"><image id="a" width="5" height="5"/></svg>)");
    writeText(from / "fonts" / "schoen.ttf", "font");
    const auto created = store.createEvent("Neu", std::nullopt);
    REQUIRE(created.has_value());
    const auto to = store.eventFolder();
    REQUIRE(to != from);
    REQUIRE(fs::is_regular_file(to / "templates" / "a.svg"));
    REQUIRE(fs::is_regular_file(to / "fonts" / "schoen.ttf"));
    REQUIRE(store.event().theme == event.theme);
    const auto prepared = Pbox::toPhotoboxConfig(store.event(), to, {1280, 720});
    REQUIRE(prepared.problems.empty());
    REQUIRE(prepared.config.look.title_font == (to / "fonts" / "schoen.ttf").string());
}

TEST_CASE("a new event without such folders has none", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    REQUIRE(store.createEvent("Neu", std::nullopt).has_value());
    REQUIRE_FALSE(fs::exists(store.eventFolder() / "templates"));
    REQUIRE_FALSE(fs::exists(store.eventFolder() / "fonts"));
}

TEST_CASE("a new event survives a template folder that cannot be copied", "[settings][store]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::SettingsStore store{dir.path()};
    const auto from = store.eventFolder();
    const auto templates = from / "templates";
    fs::create_directories(templates);
    writeText(templates / "a.svg", "<svg/>");
    fs::permissions(templates, fs::perms::none);
    std::error_code hidden;
    // Root may read anything, so nothing would stop the copy there.
    if (fs::exists(templates / "a.svg", hidden))
    {
        fs::permissions(templates, fs::perms::owner_all);
        SKIP("The tests run as root, so nothing is unreadable");
    }
    const auto events_before = store.events().size();
    const auto created = store.createEvent("Neu", std::nullopt);
    fs::permissions(templates, fs::perms::owner_all);
    REQUIRE_FALSE(created.has_value());
    // It names what could not be made, and not a file in a folder that is gone again.
    REQUIRE(created.error().front().file.parent_path() == fs::path{"events"});
    REQUIRE(store.events().size() == events_before);
    REQUIRE(store.eventFolder() == from);
}
