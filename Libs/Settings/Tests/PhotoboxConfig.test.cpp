// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Settings/PhotoboxConfig.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <Pbox/Testing/TestPrinter.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;

namespace
{
// The same layout as Libs/Collage/Tests/Templates/two-slots.svg.
constexpr std::string_view kTwoSlots = R"(<svg xmlns="http://www.w3.org/2000/svg" width="150mm" height="100mm"
     viewBox="0 0 150 100">
  <rect x="0" y="0" width="150" height="100" fill="#336699"/>
  <image id="photo1" x="10" y="10" width="60" height="80"/>
  <image id="photo2" x="80" y="10" width="60" height="80"/>
</svg>)";

// A settings folder with one event, whose folder holds the template.
struct EventFolder
{
    EventFolder()
    {
        std::filesystem::create_directories(path / "templates");
        std::ofstream{path / "templates" / "two-slots.svg"} << kTwoSlots;
    }

    Pbox::Testing::TempDir root;
    std::filesystem::path path{root.path() / "events" / "party"};
};

Pbox::SessionSettings collageSession(std::string id,
                                     std::vector<std::string> slots,
                                     std::filesystem::path file = "templates/two-slots.svg")
{
    return {.id = std::move(id),
            .name = "Collage",
            .color = {0x00897B},
            .collage = Pbox::CollageSettings{
                .template_file = std::move(file), .slots = std::move(slots), .capture = Pbox::CaptureMode::Manual}};
}

bool near(Pbox::Size actual, Pbox::Size expected)
{
    return std::abs(actual.width - expected.width) <= 1 and std::abs(actual.height - expected.height) <= 1;
}
} // namespace

TEST_CASE("event settings become the core config", "[settings][config]")
{
    const EventFolder folder;
    Pbox::EventSettings event;
    event.countdown = 5s;
    event.preview_duration = 8s;
    event.download_duration = 50s;
    event.capture_timeout = 12s;
    event.camera_recovery_timeout = 40s;
    event.sessions = {{.id = "single", .name = "Einzelfoto", .color = {0xC2185B}},
                      {.id = "duo", .name = "Zu zweit", .color = {0x00897B}}};

    const auto prepared = Pbox::toPhotoboxConfig(event, folder.path, {1280, 720});
    REQUIRE(prepared.problems.empty());
    const auto &config = prepared.config;
    REQUIRE(config.sessions.size() == 2);
    REQUIRE(config.sessions[1].id == "duo");
    REQUIRE(config.sessions[1].name == "Zu zweit");
    REQUIRE(config.sessions[1].color_rgb == 0x00897B);
    REQUIRE(config.session_types.size() == 2);
    REQUIRE(config.countdown == 5s);
    REQUIRE(config.preview_duration == 8s);
    REQUIRE(config.download_duration == 50s);
    REQUIRE(config.capture_timeout == 12s);
    REQUIRE(config.camera_recovery_timeout == 40s);
    REQUIRE(config.preview_size == Pbox::Size{1280, 720});
    // The box tells events apart by their folder, which keeps its name for good.
    REQUIRE(config.event_id == folder.path.filename().string());
}

TEST_CASE("sessions carry their print rules", "[settings][config][print]")
{
    Pbox::EventSettings event;
    event.print_confirm_delay = 7s;
    const Pbox::SessionSettings session{
        .id = "single", .name = "Einzelfoto", .print = Pbox::PrintMode::Always, .max_copies = 2};
    REQUIRE(Pbox::printRules(session, event) ==
            Pbox::PrintRules{.mode = Pbox::PrintMode::Always, .max_copies = 2, .confirm_delay = 7s});
}

TEST_CASE("a session with printing off offers no prints", "[settings][config][print]")
{
    const EventFolder folder;
    Pbox::EventSettings event;
    event.sessions = {{.id = "single", .name = "Einzelfoto", .print = Pbox::PrintMode::Off}};
    auto prepared = Pbox::toPhotoboxConfig(event, folder.path, {320, 240});
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Photobox photobox{
        manual.runtime(), {.camera = camera, .services = {.printer = &printer}}, std::move(prepared.config)};
    std::optional<Pbox::GuestState> last;
    photobox.addObserver([&](const Pbox::GuestState &state) { last = state; });
    photobox.startSession("single");
    manual.executor.runReady();
    manual.executor.advanceBy(event.countdown);
    camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({640, 480}, 1).view()));
    manual.executor.runReady();
    REQUIRE(last->screen == Pbox::GuestScreen::Presentation);
    REQUIRE_FALSE(last->session.print.has_value());
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("the config says whether a session prints", "[settings][config][print]")
{
    const EventFolder folder;
    Pbox::EventSettings event;
    event.sessions = {{.id = "single", .name = "Einzelfoto", .print = Pbox::PrintMode::Off},
                      {.id = "duo", .name = "Zu zweit", .print = Pbox::PrintMode::Off}};
    REQUIRE_FALSE(Pbox::toPhotoboxConfig(event, folder.path, {320, 240}).config.prints);
    event.sessions[1].print = Pbox::PrintMode::OnRequest;
    REQUIRE(Pbox::toPhotoboxConfig(event, folder.path, {320, 240}).config.prints);
}

TEST_CASE("collage sessions get their template", "[settings][config][collage]")
{
    const EventFolder folder;
    Pbox::EventSettings event;
    event.shot_preview_duration = 3s;
    event.next_shot_timeout = 30s;
    const auto session = collageSession("duo", {"photo2", "photo1"});

    const auto plan = Pbox::prepareCollagePlan(*session.collage, folder.path, event);
    REQUIRE(plan.has_value());
    REQUIRE(plan->slots.size() == 2);
    REQUIRE(plan->slots[0].id == "photo2");
    REQUIRE(near(plan->slots[0].size, {709, 945}));
    REQUIRE(plan->capture == Pbox::CaptureMode::Manual);
    REQUIRE(plan->shot_preview_duration == 3s);
    REQUIRE(plan->next_shot_timeout == 30s);

    event.sessions = {session};
    const auto prepared = Pbox::toPhotoboxConfig(event, folder.path, {1280, 720});
    REQUIRE(prepared.problems.empty());
    REQUIRE(prepared.config.sessions.size() == 1);
    REQUIRE(prepared.config.session_types.contains("duo"));
}

TEST_CASE("a missing template leaves the session out", "[settings][config][collage]")
{
    const EventFolder folder;
    Pbox::EventSettings event;
    event.sessions = {{.id = "single", .name = "Einzelfoto"},
                      collageSession("duo", {"photo1"}, "templates/missing.svg")};

    const auto prepared = Pbox::toPhotoboxConfig(event, folder.path, {1280, 720});
    REQUIRE(prepared.config.sessions.size() == 1);
    REQUIRE(prepared.config.sessions.front().id == "single");
    REQUIRE_FALSE(prepared.config.session_types.contains("duo"));
    REQUIRE(prepared.problems.size() == 1);
    REQUIRE(prepared.problems.front().file == std::filesystem::path{"events/party/event.json"});
    REQUIRE(prepared.problems.front().field == "sessions[1].collage.template_file");
    REQUIRE(prepared.problems.front().message == "the template file cannot be read");
}

TEST_CASE("a renamed slot leaves the session out", "[settings][config][collage]")
{
    const EventFolder folder;
    Pbox::EventSettings event;
    event.sessions = {collageSession("duo", {"photo1", "photo9"})};

    const auto prepared = Pbox::toPhotoboxConfig(event, folder.path, {1280, 720});
    REQUIRE(prepared.config.sessions.empty());
    REQUIRE(prepared.problems.size() == 1);
    REQUIRE(prepared.problems.front().field == "sessions[0].collage.slots");
    REQUIRE(prepared.problems.front().message == "the template has no photo slot 'photo9'");
}

TEST_CASE("buzzers point at their sessions", "[settings][config][esphome]")
{
    const EventFolder folder;
    Pbox::EventSettings event;
    event.sessions = {{.id = "single", .name = "Einzelfoto", .triggers = {"button-1"}},
                      {.id = "duo", .name = "Zu zweit", .triggers = {"button-2", "button-3"}}};
    const auto prepared = Pbox::toPhotoboxConfig(event, folder.path, {320, 240});
    REQUIRE(prepared.config.buzzers ==
            std::map<std::string, std::string>{{"button-1", "single"}, {"button-2", "duo"}, {"button-3", "duo"}});
}
