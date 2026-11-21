// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <Pbox/Collage/CollageTemplate.hpp>
#include <Pbox/Collage/Render.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Logging/LogBuffer.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <catch2/catch_test_macros.hpp>
#include "FakeDevices.hpp"

using namespace std::chrono_literals;
namespace fs = std::filesystem;
using Pbox::GuestScreen;
using Pbox::Testing::ControllerRig;

namespace
{
std::string contentOf(const fs::path &file)
{
    std::ifstream stream{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, {}};
}

void writeText(const fs::path &file, std::string_view text)
{
    fs::create_directories(file.parent_path());
    std::ofstream{file, std::ios::binary} << text;
}

// Watches what guests see.
struct Screen
{
    explicit Screen(ControllerRig &rig)
    {
        rig.controller.photobox().addObserver([this](const Pbox::GuestState &state) { states.push_back(state); });
        rig.settle();
    }

    const Pbox::GuestState &last() const
    {
        return states.back();
    }

    std::vector<Pbox::GuestState> states;
};

// Takes the photo of a running single session, so it reaches its presentation.
void takePhoto(ControllerRig &rig)
{
    rig.advance(rig.controller.snapshot().event.countdown);
    rig.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    rig.settle();
}
} // namespace

TEST_CASE("the box starts with what the files say", "[box]")
{
    ControllerRig rig{[](const fs::path &root) {
        writeText(root / "box.json", R"({"current_event": "fest"})");
        writeText(root / "events" / "fest" / "event.json",
                  R"({"name": "Fest", "sessions": [{"id": "a", "name": "A"}, {"id": "b", "name": "B"}]})");
    }};
    const Screen screen{rig};
    REQUIRE(screen.last().sessions.size() == 2);
    REQUIRE(rig.fakes.built.size() == 1);
    REQUIRE(rig.fakes.built.front().event_folder == rig.dir.path() / "events" / "fest");
    REQUIRE(rig.controller.snapshot().event.name == "Fest");
}

TEST_CASE("an event change reaches the next session", "[box]")
{
    ControllerRig rig;
    const Screen screen{rig};
    auto event = rig.controller.snapshot().event;
    event.countdown = 5s;
    REQUIRE(rig.apply(rig.controller.applyEvent(event)).empty());
    REQUIRE(contentOf(rig.dir.path() / "events" / "mein-event" / "event.json").contains("\"countdown\": 5"));
    rig.controller.photobox().startSession("single");
    rig.settle();
    REQUIRE(screen.last().session.countdown_remaining == 5);
}

TEST_CASE("a bad event change changes nothing", "[box]")
{
    ControllerRig rig;
    const Screen screen{rig};
    const auto file = rig.dir.path() / "events" / "mein-event" / "event.json";
    const auto before = contentOf(file);
    auto event = rig.controller.snapshot().event;
    event.countdown = 5s;
    event.sessions.front().name = "";
    const auto problems = rig.apply(rig.controller.applyEvent(event));
    REQUIRE(problems.size() == 1);
    REQUIRE(problems.front().field == "sessions[0].name");
    REQUIRE(problems.front().message == "must not be empty");
    REQUIRE(contentOf(file) == before);
    rig.controller.photobox().startSession("single");
    rig.settle();
    REQUIRE(screen.last().session.countdown_remaining == 3);
}

TEST_CASE("switching the event builds devices for its folder", "[box]")
{
    ControllerRig rig;
    REQUIRE(rig.apply(rig.controller.createEvent("Hochzeit", {})).empty());
    REQUIRE(rig.fakes.built.size() == 2);
    REQUIRE(rig.fakes.built.back().event_id == "hochzeit");
    REQUIRE(rig.controller.snapshot().event_id == "hochzeit");
    REQUIRE(rig.apply(rig.controller.switchEvent("mein-event")).empty());
    REQUIRE(rig.fakes.built.size() == 3);
    REQUIRE(rig.fakes.built.back().event_folder == rig.dir.path() / "events" / "mein-event");
    REQUIRE(rig.controller.snapshot().events.size() == 2);
}

TEST_CASE("a change waits for the guests", "[box]")
{
    ControllerRig rig;
    const Screen screen{rig};
    rig.controller.photobox().startSession("single");
    rig.settle();
    ControllerRig::Result result{rig};
    auto box = rig.controller.snapshot().box;
    box.developer_mode = true;
    rig.start(result, rig.controller.applyBox(box));
    REQUIRE_FALSE(result.problems.has_value());
    REQUIRE(screen.last().paused);
    // New devices are only built once the old ones stopped, so nothing shares a port or a folder.
    REQUIRE(rig.fakes.built.size() == 1);
    takePhoto(rig);
    // The download keeps the result up, then the box is idle and the change goes through.
    rig.advance(60s);
    REQUIRE(result.problems.has_value());
    REQUIRE(result.problems->empty());
    REQUIRE(rig.fakes.built.size() == 2);
    REQUIRE_FALSE(screen.last().paused);
}

TEST_CASE("applies run one after another", "[box]")
{
    ControllerRig rig;
    auto event = rig.controller.snapshot().event;
    event.countdown = 4s;
    REQUIRE(rig.apply(rig.controller.applyEvent(event)).empty());
    event.countdown = 6s;
    REQUIRE(rig.apply(rig.controller.applyEvent(event)).empty());
    REQUIRE(rig.controller.snapshot().event.countdown == 6s);
    REQUIRE(contentOf(rig.dir.path() / "events" / "mein-event" / "event.json").contains("\"countdown\": 6"));

    // A change asked for while another waits for the guests is refused.
    rig.controller.photobox().startSession("single");
    rig.settle();
    ControllerRig::Result waiting{rig};
    auto box = rig.controller.snapshot().box;
    box.developer_mode = true;
    rig.start(waiting, rig.controller.applyBox(box));
    const auto refused = rig.apply(rig.controller.applyEvent(event));
    REQUIRE(refused.size() == 1);
    REQUIRE(refused.front().message == "another change is still being applied, try again once it is done");
    takePhoto(rig);
    rig.advance(60s);
    REQUIRE(waiting.problems.has_value());
}

TEST_CASE("a broken box.json is kept unless replaced", "[box]")
{
    ControllerRig rig{[](const fs::path &root) { writeText(root / "box.json", "{"); }};
    REQUIRE(rig.controller.snapshot().box_broken);
    const auto kept = rig.apply(rig.controller.applyBox(Pbox::BoxSettings{}));
    REQUIRE(kept.size() == 1);
    REQUIRE(kept.front().file == "box.json");
    REQUIRE(rig.apply(rig.controller.applyBox(Pbox::BoxSettings{}, Pbox::BrokenFile::Replace)).empty());
    REQUIRE_FALSE(rig.controller.snapshot().box_broken);
}

TEST_CASE("a device that cannot be built is left out and shown", "[box]")
{
    ControllerRig rig;
    rig.fakes.left_out = {{.name = "phone_download",
                           .kind = Pbox::DeviceKind::PhoneDownload,
                           .health = Pbox::DeviceHealth::Error,
                           .detail = "Port 8080 belegt"}};
    auto box = rig.controller.snapshot().box;
    box.developer_mode = true;
    REQUIRE(rig.apply(rig.controller.applyBox(box)).empty());
    REQUIRE(rig.fakes.built.size() == 2);
}

TEST_CASE("a new PIN rebuilds no device", "[box]")
{
    ControllerRig rig;
    auto box = rig.controller.snapshot().box;
    box.admin_pin = "2468";
    REQUIRE(rig.apply(rig.controller.applyBox(box)).empty());
    REQUIRE(rig.fakes.built.size() == 1);
    REQUIRE(rig.controller.snapshot().box.admin_pin == "2468");
}

TEST_CASE("the camera hears whether to keep its photos", "[box]")
{
    ControllerRig rig{[](const fs::path &root) {
        writeText(root / "box.json", R"({"current_event": "fest", "keep_photos_on_camera": true})");
        writeText(root / "events" / "fest" / "event.json", R"({"name": "Fest"})");
    }};
    REQUIRE(rig.camera_settings.keep_photos == true);
    auto box = rig.controller.snapshot().box;
    box.keep_photos_on_camera = false;
    REQUIRE(rig.apply(rig.controller.applyBox(box)).empty());
    REQUIRE(rig.camera_settings.keep_photos == false);
    REQUIRE(rig.fakes.built.size() == 1);
}

TEST_CASE("devices of one folder never run twice at once", "[box]")
{
    ControllerRig rig;
    auto box = rig.controller.snapshot().box;
    box.developer_mode = true;
    REQUIRE(rig.apply(rig.controller.applyBox(box)).empty());
    REQUIRE(rig.apply(rig.controller.createEvent("Hochzeit", {})).empty());
    REQUIRE(rig.apply(rig.controller.switchEvent("mein-event")).empty());
    REQUIRE_FALSE(rig.fakes.overlapped);
    // Every set but the one in use was shut down already.
    for (std::size_t i = 0; i + 1 < rig.fakes.built.size(); ++i)
    {
        REQUIRE(rig.fakes.built[i].storage_shut_down);
    }
}

TEST_CASE("an event change keeps the Wi-Fi code", "[box]")
{
    ControllerRig rig;
    const Screen screen{rig};
    auto event = rig.controller.snapshot().event;
    event.name = "Umbenannt";
    REQUIRE(rig.apply(rig.controller.applyEvent(event)).empty());
    rig.controller.photobox().startSession("single");
    rig.settle();
    takePhoto(rig);
    REQUIRE(screen.last().screen == GuestScreen::Presentation);
    REQUIRE(screen.last().phone.has_value());
    REQUIRE(screen.last().phone->wifi_join == "WIFI:T:nopass;S:Photobox;;");
}

TEST_CASE("a shutdown while a change waits builds no new devices", "[box]")
{
    ControllerRig rig;
    rig.controller.photobox().startSession("single");
    rig.settle();
    ControllerRig::Result result{rig};
    auto box = rig.controller.snapshot().box;
    box.developer_mode = true;
    rig.start(result, rig.controller.applyBox(box));
    // The rig shuts down with the change still waiting. The devices must stop, and no new ones may be built.
    rig.shutDown();
    REQUIRE_FALSE(result.problems.has_value());
    REQUIRE(rig.fakes.built.size() == 1);
}

TEST_CASE("a change whose caller stops waiting goes on to its end and leaves the box free for the next", "[box]")
{
    ControllerRig rig;
    rig.controller.photobox().startSession("single");
    rig.settle();
    // New buzzer sessions hand the devices back, so this change waits for the running session.
    auto event = rig.controller.snapshot().event;
    event.sessions.front().triggers = {"button-1"};
    ControllerRig::Result left{rig};
    rig.start(left, rig.controller.applyEvent(event));
    REQUIRE_FALSE(left.problems.has_value());
    // The box's own scope runs the change, so a stop from its caller does not reach it. Only a shutdown does.
    left.scope.request_stop();
    rig.settle();
    REQUIRE_FALSE(left.problems.has_value());
    // The session ends first, so the next change has nothing to wait for.
    takePhoto(rig);
    rig.advance(60s);
    REQUIRE(left.problems.has_value());
    REQUIRE(left.problems->empty());
    REQUIRE(rig.apply(rig.controller.applyBox(rig.controller.snapshot().box)).empty());
}

TEST_CASE("the status lists every device", "[box][status]")
{
    ControllerRig rig{[](const fs::path &root) {
                          writeText(root / "box.json",
                                    R"({"phone_download": {"address": "http://192.168.4.1:8080", "port": 8080}})");
                      },
                      {"button-1"}};
    const auto rows = rig.controller.deviceStatus().rows();
    REQUIRE(rows == std::vector<Pbox::DeviceStatus>{
                        {.name = "camera", .kind = Pbox::DeviceKind::Camera, .health = Pbox::DeviceHealth::Ok},
                        {.name = "printer", .kind = Pbox::DeviceKind::Printer, .health = Pbox::DeviceHealth::Ok},
                        {.name = "phone_download",
                         .kind = Pbox::DeviceKind::PhoneDownload,
                         .health = Pbox::DeviceHealth::Ok,
                         .detail = "http://192.168.4.1:8080"},
                        {.name = "button-1", .kind = Pbox::DeviceKind::Buzzer, .health = Pbox::DeviceHealth::Ok}});
}

TEST_CASE("a printer's health reaches the status", "[box][status]")
{
    ControllerRig rig;
    int changes{0};
    rig.controller.deviceStatus().setObserver([&changes] { ++changes; });
    rig.fakes.built.front().printer->setHealth(Pbox::DeviceHealth::Error);
    REQUIRE(changes == 1);
    const auto rows = rig.controller.deviceStatus().rows();
    REQUIRE(rows[1].kind == Pbox::DeviceKind::Printer);
    REQUIRE(rows[1].health == Pbox::DeviceHealth::Error);
}

TEST_CASE("waiting photos show as detail", "[box][status]")
{
    ControllerRig rig{[](const fs::path &root) {
        writeText(
            root / "box.json",
            R"({"storage": [{"id": "cloud", "webdav": {"url": "https://cloud.example.org/dav", "user": "box", "password": "x"}}]})");
    }};
    rig.fakes.backlog = {{"cloud", 2}};
    const auto rows = rig.controller.deviceStatus().rows();
    const auto cloud = std::ranges::find(rows, std::string{"cloud"}, &Pbox::DeviceStatus::name);
    REQUIRE(cloud != rows.end());
    REQUIRE(cloud->kind == Pbox::DeviceKind::StorageTarget);
    REQUIRE(cloud->detail == "2 Fotos warten");
    REQUIRE(cloud->waiting == 2);
}

namespace
{
void withTwoTargets(const fs::path &root)
{
    writeText(root / "box.json",
              R"({"storage": [{"id": "cloud", "webdav": {"url": "https://a/dav", "user": "box", "password": "x"}},
                        {"id": "nas", "webdav": {"url": "https://b/dav", "user": "box", "password": "x"}}]})");
}
} // namespace

namespace
{
Pbox::BoxSettings withoutCloud(Pbox::BoxSettings box)
{
    std::erase_if(box.storage, [](const Pbox::StorageTargetSettings &target) { return target.id == "cloud"; });
    return box;
}

std::string queueOf(const fs::path &event_folder)
{
    std::ifstream in{event_folder / "uploads.txt"};
    return {std::istreambuf_iterator<char>{in}, {}};
}

// A queue with a line for each target, and the photo it names.
void writeQueue(const fs::path &event_folder)
{
    writeText(event_folder / "uploads.txt", "cloud\tphotos/a.jpg\nnas\tphotos/a.jpg\n");
    writeText(event_folder / "photos" / "a.jpg", "x");
}

fs::path openEvent(ControllerRig &rig)
{
    return rig.dir.path() / "events" / rig.controller.snapshot().event_id;
}
} // namespace

TEST_CASE("a removed target's uploads are forgotten before the new storage opens", "[box][storage]")
{
    ControllerRig rig{withTwoTargets};
    const auto event = openEvent(rig);
    writeQueue(event);
    REQUIRE(rig.apply(rig.controller.applyBox(withoutCloud(rig.controller.snapshot().box))).empty());
    REQUIRE_FALSE(queueOf(event).contains("cloud"));
    REQUIRE(queueOf(event).contains("nas\tphotos/a.jpg"));
    REQUIRE(fs::exists(event / "photos" / "a.jpg"));
    REQUIRE(rig.fakes.built.back().data_folder == rig.dir.path());
}

TEST_CASE("a removed target's uploads go from every other event, so a new target with its id gets none",
          "[box][storage]")
{
    ControllerRig rig{withTwoTargets};
    const auto first = openEvent(rig);
    writeQueue(first);
    REQUIRE(rig.apply(rig.controller.createEvent("Hochzeit", {})).empty());
    REQUIRE(rig.apply(rig.controller.applyBox(withoutCloud(rig.controller.snapshot().box))).empty());
    REQUIRE_FALSE(queueOf(first).contains("cloud"));
    REQUIRE(queueOf(first).contains("nas\tphotos/a.jpg"));
    // The photo stays, and it can be sent again.
    REQUIRE(fs::exists(first / "photos" / "a.jpg"));
}

TEST_CASE("a build that fails does not bring a removed target's uploads back", "[box][storage]")
{
    ControllerRig rig{withTwoTargets};
    const auto first = openEvent(rig);
    writeQueue(first);
    rig.fakes.build_fails = true;
    // The change fails, so it gives no list of problems.
    ControllerRig::Result failed{rig};
    rig.start(failed, rig.controller.applyBox(withoutCloud(rig.controller.snapshot().box)));
    REQUIRE_FALSE(failed.problems.has_value());
    REQUIRE_FALSE(queueOf(first).contains("cloud"));
    // Going to another event afterwards leaves nothing behind in this one.
    rig.fakes.build_fails = false;
    REQUIRE(rig.apply(rig.controller.createEvent("Hochzeit", {})).empty());
    REQUIRE_FALSE(queueOf(first).contains("cloud"));
}

TEST_CASE("a target that stays and a box that is refused keep their uploads", "[box][storage]")
{
    ControllerRig rig{withTwoTargets};
    const auto event = openEvent(rig);
    writeQueue(event);
    auto changed = rig.controller.snapshot().box;
    changed.storage.front().webdav->user = "anders";
    REQUIRE(rig.apply(rig.controller.applyBox(changed)).empty());
    REQUIRE(queueOf(event).contains("cloud"));
    auto refused = withoutCloud(rig.controller.snapshot().box);
    refused.storage.front().id = "Bad Id";
    REQUIRE_FALSE(rig.apply(rig.controller.applyBox(refused)).empty());
    REQUIRE(queueOf(event).contains("cloud"));
}

TEST_CASE("resend asks the storage for that target", "[box][storage]")
{
    ControllerRig rig{withTwoTargets};
    rig.controller.deviceStatus().resend("nas");
    REQUIRE(rig.fakes.resent == std::vector<std::string>{"nas"});
    rig.shutDown();
    // The storage is gone by now, so this must not reach it.
    rig.controller.deviceStatus().resend("cloud");
    REQUIRE(rig.fakes.resent == std::vector<std::string>{"nas"});
}

TEST_CASE("a device left out shows why", "[box][status]")
{
    ControllerRig rig;
    rig.fakes.left_out = {{.name = "phone_download",
                           .kind = Pbox::DeviceKind::PhoneDownload,
                           .health = Pbox::DeviceHealth::Error,
                           .detail = "Port 8080 belegt"}};
    auto box = rig.controller.snapshot().box;
    box.developer_mode = true;
    REQUIRE(rig.apply(rig.controller.applyBox(box)).empty());
    const auto rows = rig.controller.deviceStatus().rows();
    REQUIRE(rows.back() == rig.fakes.left_out.front());
}

TEST_CASE("the camera row follows the camera", "[box][status]")
{
    ControllerRig rig;
    rig.camera.setHealth(Pbox::DeviceHealth::Connecting);
    rig.settle();
    REQUIRE(rig.controller.deviceStatus().rows().front().health == Pbox::DeviceHealth::Connecting);
}

TEST_CASE("the status is safe after shutdown", "[box][status]")
{
    ControllerRig rig{[](const fs::path &root) {
        writeText(
            root / "box.json",
            R"({"storage": [{"id": "cloud", "webdav": {"url": "https://cloud.example.org/dav", "user": "box", "password": "x"}}]})");
    }};
    rig.fakes.backlog = {{"cloud", 2}};
    rig.shutDown();
    // Only the camera's row is left, and nothing reads the stopped storage.
    REQUIRE(rig.controller.deviceStatus().rows().size() == 1);
}

namespace
{
constexpr std::string_view kCollageSvg =
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="150mm" height="100mm" viewBox="0 0 150 100">)"
    R"(<image id="first" x="0" y="0" width="70" height="100"/>)"
    R"(<image id="second" x="80" y="0" width="70" height="100"/></svg>)";

std::expected<std::vector<std::string>, std::string> slotsOf(ControllerRig &rig, const fs::path &relative)
{
    std::optional<std::expected<std::vector<std::string>, std::string>> answer;
    exec::async_scope scope;
    scope.spawn(rig.controller.adminRequests().templateSlots(relative) |
                stdexec::then([&](auto slots) noexcept { answer.emplace(std::move(slots)); }) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    rig.settle();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(answer.has_value());
    return std::move(*answer);
}

std::expected<Pbox::EncodedImage, std::string> previewOf(ControllerRig &rig, const Pbox::CollageSettings &collage)
{
    std::optional<std::expected<Pbox::EncodedImage, std::string>> answer;
    exec::async_scope scope;
    scope.spawn(rig.controller.adminRequests().previewCollage(collage) |
                stdexec::then([&](auto preview) noexcept { answer.emplace(std::move(preview)); }) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    rig.settle();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(answer.has_value());
    return std::move(*answer);
}
} // namespace

TEST_CASE("the slots come in document order", "[box][collage]")
{
    ControllerRig rig;
    writeText(openEvent(rig) / "templates" / "a.svg", kCollageSvg);
    const auto slots = slotsOf(rig, "templates/a.svg");
    REQUIRE(slots == std::vector<std::string>{"first", "second"});
}

TEST_CASE("the preview fills every chosen slot", "[box][collage]")
{
    ControllerRig rig;
    writeText(openEvent(rig) / "templates" / "a.svg", kCollageSvg);
    const auto preview = previewOf(rig, {.template_file = "templates/a.svg", .slots = {"first", "second"}});
    REQUIRE(preview.has_value());
    const auto size = Pbox::readJpegSize(preview->bytes());
    REQUIRE(std::max(size.width, size.height) <= 800);
    REQUIRE(std::max(size.width, size.height) >= 790);
    const auto filled = Pbox::decodeJpegScaled(preview->bytes(), size);
    // The empty template is white where the slots are, and the patterns are not.
    const auto empty = previewOf(rig, {.template_file = "templates/a.svg", .slots = {}});
    REQUIRE(empty.has_value());
    const auto blank = Pbox::decodeJpegScaled(empty->bytes(), size);
    const auto filled_pixels = filled.view().rgba;
    const auto blank_pixels = blank.view().rgba;
    REQUIRE(filled_pixels.size() == blank_pixels.size());
    const auto differing =
        std::ranges::distance(std::views::zip(filled_pixels, blank_pixels) |
                              std::views::filter([](auto pair) { return std::get<0>(pair) != std::get<1>(pair); }));
    REQUIRE(differing > static_cast<std::ptrdiff_t>(filled_pixels.size() / 2));
}

TEST_CASE("a broken template is a problem, not a throw", "[box][collage]")
{
    ControllerRig rig;
    writeText(openEvent(rig) / "templates" / "broken.svg", "<svg");
    REQUIRE_FALSE(slotsOf(rig, "templates/broken.svg").has_value());
    REQUIRE_FALSE(slotsOf(rig, "templates/gone.svg").has_value());
    REQUIRE_FALSE(previewOf(rig, {.template_file = "templates/broken.svg", .slots = {"first"}}).has_value());
    writeText(openEvent(rig) / "templates" / "a.svg", kCollageSvg);
    const auto unknown = previewOf(rig, {.template_file = "templates/a.svg", .slots = {"nope"}});
    REQUIRE_FALSE(unknown.has_value());
    REQUIRE(unknown.error().contains("nope"));
}

namespace
{
constexpr std::string_view kTextSvg =
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="150mm" height="100mm" viewBox="0 0 150 100">)"
    R"(<text font-family="Great Vibes" font-size="30" x="10" y="60">Anna</text></svg>)";
const fs::path kFont{PBOX_BOX_TEST_FONT};

// lunasvg's font table belongs to the whole process. CTest gives each case its own one, so a case starts without fonts.
const Pbox::CollageSettings kTextCollage{.template_file = "templates/text.svg", .slots = {}};

void withFonts(const fs::path &root)
{
    writeText(root / "box.json", R"({"current_event": "fest"})");
    writeText(root / "events" / "fest" / "event.json", R"({"sessions": [{"id": "a", "name": "A"}]})");
    writeText(root / "events" / "fest" / "templates" / "text.svg", kTextSvg);
}

bool logHasLine(std::string_view part)
{
    // A line reaches the buffer only once quill's backend has written it.
    for (int attempt = 0; attempt < 500; ++attempt)
    {
        if (std::ranges::any_of(Pbox::recentLogLines(), [&](const std::string &line) { return line.contains(part); }))
        {
            return true;
        }
        std::this_thread::sleep_for(10ms);
    }
    return false;
}
} // namespace

TEST_CASE("an event's fonts are known when the box starts", "[box][fonts]")
{
    // The log's backend only runs once it was started, and these tests do not start it otherwise.
    Pbox::setupLogging();
    // Rendered before the box starts, so the font is not known yet.
    const auto template_without = Pbox::CollageTemplate::fromSvg(std::string{kTextSvg});
    REQUIRE(template_without.has_value());
    const auto without = Pbox::renderCollagePreview(*template_without, {}, template_without->printSize());

    ControllerRig rig{[](const fs::path &root) {
        withFonts(root);
        const auto fonts = root / "events" / "fest" / "fonts";
        fs::create_directories(fonts);
        fs::copy_file(kFont, fonts / "great-vibes.ttf");
        writeText(fonts / "broken.ttf", "This is plain text.");
    }};
    const auto preview = previewOf(rig, kTextCollage);
    REQUIRE(preview.has_value());
    const auto with = Pbox::renderCollagePreview(*template_without, {}, template_without->printSize());
    REQUIRE_FALSE(std::ranges::equal(without.bytes(), with.bytes()));
    REQUIRE(logHasLine("broken.ttf"));
}

TEST_CASE("a failed save shows on the status page", "[box]")
{
    ControllerRig rig;
    const auto localRows = [&] {
        return std::ranges::count(
            rig.controller.deviceStatus().rows(), Pbox::DeviceKind::LocalFolder, &Pbox::DeviceStatus::kind);
    };
    REQUIRE(localRows() == 0);

    rig.fakes.saves_failing = true;
    REQUIRE(localRows() == 1);
    const auto rows = rig.controller.deviceStatus().rows();
    const auto row = std::ranges::find(rows, Pbox::DeviceKind::LocalFolder, &Pbox::DeviceStatus::kind);
    REQUIRE(row->health == Pbox::DeviceHealth::Error);
    REQUIRE_FALSE(row->detail.empty());

    rig.fakes.saves_failing = false;
    REQUIRE(localRows() == 0);
}

TEST_CASE("a picked font counts at once", "[box][fonts]")
{
    ControllerRig rig{[](const fs::path &root) { withFonts(root); }};
    const auto before = previewOf(rig, kTextCollage);
    REQUIRE(before.has_value());

    std::optional<std::expected<fs::path, std::string>> answer;
    exec::async_scope scope;
    scope.spawn(rig.controller.adminRequests().importFile(kFont, Pbox::ImportPlace::Fonts) |
                stdexec::then([&](auto imported) noexcept { answer.emplace(std::move(imported)); }) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    rig.settle();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(answer.has_value());
    REQUIRE(answer->has_value());

    const auto after = previewOf(rig, kTextCollage);
    REQUIRE(after.has_value());
    REQUIRE_FALSE(std::ranges::equal(before->bytes(), after->bytes()));
}

TEST_CASE("a switched event brings its fonts", "[box][fonts]")
{
    ControllerRig rig{[](const fs::path &root) { withFonts(root); }};
    const auto before = previewOf(rig, kTextCollage);
    REQUIRE(before.has_value());

    REQUIRE(rig.apply(rig.controller.createEvent("Hochzeit", {})).empty());
    const auto event = rig.dir.path() / "events" / "hochzeit";
    writeText(event / "templates" / "text.svg", kTextSvg);
    fs::create_directories(event / "fonts");
    fs::copy_file(kFont, event / "fonts" / "great-vibes.ttf");
    REQUIRE(rig.apply(rig.controller.switchEvent("fest")).empty());
    REQUIRE(rig.apply(rig.controller.switchEvent("hochzeit")).empty());

    const auto after = previewOf(rig, kTextCollage);
    REQUIRE(after.has_value());
    REQUIRE_FALSE(std::ranges::equal(before->bytes(), after->bytes()));
}

TEST_CASE("a picked file that is no font is refused and not kept", "[box][fonts]")
{
    ControllerRig rig{[](const fs::path &root) { withFonts(root); }};
    const auto stick = rig.dir.path() / "stick";
    writeText(stick / "kaputt.ttf", "This is plain text.");

    std::optional<std::expected<fs::path, std::string>> answer;
    exec::async_scope scope;
    scope.spawn(rig.controller.adminRequests().importFile(stick / "kaputt.ttf", Pbox::ImportPlace::Fonts) |
                stdexec::then([&](auto imported) noexcept { answer.emplace(std::move(imported)); }) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    rig.settle();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(answer.has_value());
    REQUIRE_FALSE(answer->has_value());
    REQUIRE(answer->error().contains("kaputt.ttf"));
    REQUIRE_FALSE(fs::exists(rig.dir.path() / "events" / "fest" / "fonts" / "kaputt.ttf"));
}

TEST_CASE("an event without a fonts folder starts", "[box][fonts]")
{
    ControllerRig rig{[](const fs::path &root) { withFonts(root); }};
    REQUIRE_FALSE(fs::exists(rig.dir.path() / "events" / "fest" / "fonts"));
    REQUIRE(previewOf(rig, kTextCollage).has_value());
}

TEST_CASE("a session says whether it has a buzzer the box really has", "[box]")
{
    ControllerRig rig{[](const fs::path &root) {
                          writeText(root / "box.json", R"({"current_event": "fest"})");
                          writeText(root / "events" / "fest" / "event.json",
                                    R"({"sessions": [{"id": "a", "name": "A", "triggers": ["button-1"]},
                                                     {"id": "b", "name": "B", "triggers": ["gone"]},
                                                     {"id": "c", "name": "C"}]})");
                      },
                      {"button-1"}};
    Pbox::GuestState seen;
    rig.controller.photobox().addObserver([&](const Pbox::GuestState &state) { seen = state; });
    rig.settle();
    REQUIRE(seen.sessions.size() == 3);
    REQUIRE(seen.sessions[0].has_buzzer);
    REQUIRE_FALSE(seen.sessions[1].has_buzzer);
    REQUIRE_FALSE(seen.sessions[2].has_buzzer);
}

TEST_CASE("the look reaches guests", "[box]")
{
    ControllerRig rig{[](const fs::path &root) {
        writeText(root / "box.json", R"({"current_event": "fest"})");
        writeText(root / "events" / "fest" / "event.json",
                  R"({"name": "Anna & Ben", "theme": {"paper": "#112233", "title_font": "fonts/schoen.ttf"}})");
    }};
    Pbox::GuestState seen;
    rig.controller.photobox().addObserver([&](const Pbox::GuestState &state) { seen = state; });
    rig.settle();
    REQUIRE(seen.look.event_name == "Anna & Ben");
    REQUIRE(seen.look.paper_rgb == 0x112233);
    REQUIRE(seen.look.title_font == (rig.dir.path() / "events" / "fest" / "fonts" / "schoen.ttf").string());
}

TEST_CASE("devices that cannot be built at the start end in an exception", "[box]")
{
    const Pbox::Testing::TempDir dir;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::ManualExecutor settings;
    Pbox::Testing::ManualExecutor devices;
    Pbox::Testing::TestCamera camera;
    REQUIRE_THROWS_AS(Pbox::BoxController(Pbox::BoxControllerOptions{
                          .data_folder = dir.path(),
                          .runtime = manual.runtime(),
                          .settings_thread = Pbox::ExecutorScheduler{settings},
                          .printer_thread = Pbox::ExecutorScheduler{devices},
                          .storage_thread = Pbox::ExecutorScheduler{devices},
                          .camera = camera,
                          .build_devices = [](const Pbox::DeviceContext &) -> Pbox::BuiltDevices {
                              throw std::runtime_error{"no devices"};
                          }}),
                      std::runtime_error);
}

namespace
{
Pbox::GuestWarning warning(const std::string &id)
{
    return {.id = id, .importance = Pbox::WarningImportance::Problem, .text = PBOX_WARNING_TEXT("Test", id)};
}

std::vector<std::string> warningIds(const Pbox::GuestState &state)
{
    std::vector<std::string> ids;
    for (const auto &shown : state.warnings)
    {
        ids.push_back(shown.id);
    }
    return ids;
}

bool warns(const Pbox::GuestState &state, std::string_view id)
{
    return std::ranges::contains(state.warnings, id, &Pbox::GuestWarning::id);
}
} // namespace

TEST_CASE("the printer warns only while a session prints", "[box][warnings]")
{
    ControllerRig rig{[](const fs::path &root) {
        writeText(root / "box.json", R"({"current_event": "fest"})");
        writeText(
            root / "events" / "fest" / "event.json",
            R"({"sessions": [{"id": "a", "name": "A", "print": "off"}, {"id": "b", "name": "B", "print": "off"}]})");
    }};
    const Screen screen{rig};
    auto &printer = *rig.fakes.built.back().printer;
    REQUIRE_FALSE(printer.hasWarningChannel());

    auto event = rig.controller.snapshot().event;
    event.sessions.back().print = Pbox::PrintMode::OnRequest;
    REQUIRE(rig.apply(rig.controller.applyEvent(event)).empty());
    REQUIRE(printer.hasWarningChannel());
    printer.setWarnings({warning("cups.no-paper")});
    rig.settle();
    REQUIRE(warningIds(screen.last()) == std::vector<std::string>{"cups.no-paper"});

    // The warning goes as soon as the settings are saved, without waiting for the printer.
    event.sessions.back().print = Pbox::PrintMode::Off;
    REQUIRE(rig.apply(rig.controller.applyEvent(event)).empty());
    REQUIRE_FALSE(printer.hasWarningChannel());
    REQUIRE(screen.last().warnings.empty());
}

TEST_CASE("an event edit keeps one channel per device", "[box][warnings]")
{
    ControllerRig rig;
    const Screen screen{rig};
    rig.fakes.built.back().printer->setWarnings({warning("cups.no-paper")});
    rig.settle();
    REQUIRE(warningIds(screen.last()) == std::vector<std::string>{"cups.no-paper"});
    const auto before = screen.states.size();

    auto event = rig.controller.snapshot().event;
    event.countdown = 5s;
    REQUIRE(rig.apply(rig.controller.applyEvent(event)).empty());
    // The printer got its own channel back, so the warning never left nor showed twice.
    for (const auto &state : screen.states | std::views::drop(before))
    {
        REQUIRE(warningIds(state) == std::vector<std::string>{"cups.no-paper"});
    }
    REQUIRE(rig.fakes.built.back().printer->hasWarningChannel());
}

TEST_CASE("warnings stay while the devices are replaced", "[box][warnings][swap]")
{
    ControllerRig rig;
    const Screen screen{rig};
    rig.fakes.built.back().storage->setWarnings({warning("old")});
    rig.settle();
    rig.fakes.storage_warnings = {warning("new")};
    REQUIRE(rig.apply(rig.controller.createEvent("Hochzeit", {})).empty());

    const auto &states = screen.states;
    const auto first_old = std::ranges::find_if(states, [](const auto &state) { return warns(state, "old"); });
    const auto first_new = std::ranges::find_if(states, [](const auto &state) { return warns(state, "new"); });
    REQUIRE(first_old != states.end());
    REQUIRE(first_new != states.end());
    REQUIRE(first_old < first_new);
    REQUIRE(std::ranges::all_of(first_old, first_new, [](const auto &state) { return warns(state, "old"); }));
    REQUIRE(warningIds(screen.last()) == std::vector<std::string>{"new"});
    // The old storage gave its channel back before it stopped, so the new one took it over.
    REQUIRE(rig.fakes.built.front().storage_shut_down);
    REQUIRE_FALSE(rig.fakes.built.front().storage_held_channel_at_shutdown);
}

TEST_CASE("a printer that is gone takes its warnings along", "[box][warnings][swap]")
{
    ControllerRig rig;
    const Screen screen{rig};
    rig.fakes.built.back().printer->setWarnings({warning("cups.no-paper")});
    rig.settle();
    REQUIRE(warningIds(screen.last()) == std::vector<std::string>{"cups.no-paper"});
    rig.fakes.with_printer = false;
    REQUIRE(rig.apply(rig.controller.createEvent("Hochzeit", {})).empty());
    REQUIRE(rig.fakes.built.back().printer == nullptr);
    REQUIRE(screen.last().warnings.empty());
}
