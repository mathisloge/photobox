// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
#include <Pbox/Core/CameraPhoto.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Sessions/CollageSession.hpp>
#include <Pbox/Sessions/SingleSession.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/Sessions.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <Pbox/Testing/TestPrinter.hpp>
#include <Pbox/Testing/TestStorage.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>

using namespace std::chrono_literals;
using Pbox::GuestScreen;

namespace
{
// The same layout as Libs/Collage/Tests/Templates/two-slots.svg, kept here so the core tests stand alone.
constexpr std::string_view kTwoSlots = R"(<svg xmlns="http://www.w3.org/2000/svg" width="150mm" height="100mm"
     viewBox="0 0 150 100">
  <rect x="0" y="0" width="150" height="100" fill="#336699"/>
  <image id="photo1" x="10" y="10" width="60" height="80"/>
  <image id="photo2" x="80" y="10" width="60" height="80"/>
</svg>)";

struct Rgb
{
    int r;
    int g;
    int b;
};

Pbox::EncodedImage solid(Rgb colour, Pbox::Size size = {640, 480})
{
    Pbox::PixelBuffer pixels{size};
    auto rgba = pixels.rgba();
    for (std::size_t i = 0; i < rgba.size(); i += 4)
    {
        rgba[i] = static_cast<std::uint8_t>(colour.r);
        rgba[i + 1] = static_cast<std::uint8_t>(colour.g);
        rgba[i + 2] = static_cast<std::uint8_t>(colour.b);
        rgba[i + 3] = 255;
    }
    return Pbox::encodeJpeg(pixels.view());
}

Pbox::CollagePlan twoSlotPlan(Pbox::CaptureMode capture)
{
    auto collage = Pbox::CollageTemplate::fromSvg(std::string{kTwoSlots});
    REQUIRE(collage.has_value());
    auto slots = collage->slots(std::vector<std::string>{"photo1", "photo2"});
    REQUIRE(slots.has_value());
    return {.collage = std::move(*collage), .slots = std::move(*slots), .capture = capture};
}

Pbox::PhotoboxConfig collageConfig(Pbox::CaptureMode capture, Pbox::Size preview_size = {320, 240})
{
    Pbox::PhotoboxConfig config{.sessions = {{.id = "duo", .name = "Collage", .color_rgb = 0x00897B}},
                                .preview_size = preview_size};
    config.session_types.emplace("duo", Pbox::collageSession(twoSlotPlan(capture)));
    return config;
}

// The core and the workers run on their own manual executors, so a test can
// hold the render on the workers while the core moves on.
struct Fixture
{
    explicit Fixture(Pbox::PhotoboxConfig config)
        : photobox{Pbox::Runtime{.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}},
                   {.camera = camera, .services = {.printer = &printer, .storage = &storage}},
                   std::move(config)}
    {
        photobox.addObserver([this](const Pbox::GuestState &state) { states.push_back(state); });
        photobox.setPreviewObserver([this](Pbox::Preview preview) { previews.push_back(std::move(preview)); });
        settle();
    }
    Fixture(const Fixture &) = delete;
    Fixture &operator=(const Fixture &) = delete;
    Fixture(Fixture &&) = delete;
    Fixture &operator=(Fixture &&) = delete;
    ~Fixture()
    {
        shutdown();
    }

    // Runs both executors until neither has anything left to do.
    void settle()
    {
        while (core.runReady() + workers.runReady() > 0)
        {
        }
    }

    void advance(std::chrono::milliseconds duration)
    {
        core.advanceBy(duration);
        settle();
    }

    void start()
    {
        photobox.startSession("duo");
        settle();
    }

    void takeShot(Pbox::EncodedImage photo)
    {
        advance(3s);
        REQUIRE(camera.pendingCaptures() == 1);
        camera.completeCapture(std::move(photo));
        settle();
    }

    void shutdown()
    {
        if (shut_down)
        {
            return;
        }
        shut_down = true;
        exec::async_scope scope;
        bool done{false};
        scope.spawn(photobox.shutdown() | stdexec::then([&] { done = true; }));
        while (not done)
        {
            REQUIRE(core.runReady() + workers.runReady() > 0);
        }
        stdexec::sync_wait(scope.on_empty());
    }

    const Pbox::GuestState &last() const
    {
        return states.back();
    }

    Pbox::Testing::ManualExecutor core;
    Pbox::Testing::ManualExecutor workers;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Testing::TestStorage storage;
    Pbox::Photobox photobox;
    std::vector<Pbox::GuestState> states;
    std::vector<Pbox::Preview> previews;
    bool shut_down{false};
};

Rgb pixelAt(const Pbox::PixelBuffer &image, int x, int y)
{
    const auto rgba = image.view().rgba;
    const auto at = (static_cast<std::size_t>(y) * image.size().width + x) * 4;
    return {rgba[at], rgba[at + 1], rgba[at + 2]};
}
} // namespace

TEST_CASE("an automatic collage takes every shot and assembles", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.shot == 1);
    REQUIRE(f.last().session.shots == 2);

    f.takeShot(solid({255, 0, 0}));
    REQUIRE(f.last().screen == GuestScreen::ShotPreview);
    REQUIRE(f.last().session.shot == 1);
    REQUIRE(f.last().session.shot_preview_ids.size() == 1);
    REQUIRE(f.last().session.preview_id == f.last().session.shot_preview_ids.front());

    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.shot == 2);

    f.takeShot(solid({0, 255, 0}));
    REQUIRE(f.last().screen == GuestScreen::ShotPreview);
    REQUIRE(f.last().session.shot_preview_ids.size() == 2);

    // The render waits on the workers while the guests already see that the collage is coming.
    f.core.advanceBy(2s);
    f.core.runReady();
    REQUIRE(f.last().screen == GuestScreen::Processing);
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    REQUIRE(f.previews.size() == 3);
    const auto collage_size = f.previews.back().image.size();
    REQUIRE(collage_size.width <= 640);
    REQUIRE(collage_size.width >= 320);

    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().session.shot == 0);
    REQUIRE(f.last().session.shots == 0);
    REQUIRE(f.last().session.shot_preview_ids.empty());
}

TEST_CASE("a collage says where its slots are", "[collage]")
{
    auto collage = Pbox::CollageTemplate::fromSvg(std::string{kTwoSlots});
    REQUIRE(collage.has_value());
    // The admin chose to take the right slot first, against the order of the document.
    auto slots = collage->slots(std::vector<std::string>{"photo2", "photo1"});
    REQUIRE(slots.has_value());
    const auto first_x = slots->front().box.x;
    const auto second_x = slots->back().box.x;
    REQUIRE(first_x > second_x);
    Pbox::PhotoboxConfig config{.sessions = {{.id = "duo", .name = "Collage", .color_rgb = 0x00897B}},
                                .preview_size = {320, 240}};
    config.session_types.emplace("duo",
                                 Pbox::collageSession({.collage = std::move(*collage), .slots = std::move(*slots)}));

    Fixture f{std::move(config)};
    f.start();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.slot_boxes.size() == 2);
    REQUIRE(f.last().session.slot_boxes.front().x == first_x);
    REQUIRE(f.last().session.slot_boxes.back().x == second_x);
    REQUIRE(std::abs(f.last().session.collage_aspect - 1.5) <= 0.01);

    f.takeShot(solid({255, 0, 0}));
    REQUIRE(f.last().screen == GuestScreen::ShotPreview);
    REQUIRE(f.last().session.slot_boxes.size() == 2);
}

TEST_CASE("a collage prints the collage", "[collage][print]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.takeShot(solid({0, 0, 255}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    REQUIRE(f.last().session.print.has_value());
    f.photobox.press();
    f.settle();
    f.advance(4s);
    REQUIRE(f.printer.pendingJobs() == 1);
    REQUIRE(f.printer.oldestJob().copies == 1);
    // The template is 150 × 100 mm, so the collage prints at 300 dpi.
    REQUIRE(Pbox::readJpegSize(f.printer.oldestJob().image.bytes()) == Pbox::Size{1772, 1181});
}

TEST_CASE("a collage does not make way or count copies before it presents", "[collage][print]")
{
    auto config = collageConfig(Pbox::CaptureMode::Automatic);
    config.sessions.push_back({.id = "other", .name = "Noch eins"});
    config.session_types.emplace("other", Pbox::singleSession());
    Fixture f{std::move(config)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    REQUIRE(f.last().screen == GuestScreen::ShotPreview);
    f.photobox.press();
    f.photobox.trigger("other");
    f.settle();
    REQUIRE(f.last().active_session == "duo");
    REQUIRE_FALSE(f.last().session.print.has_value());
}

TEST_CASE("a collage keeps every shot and the collage", "[collage][storage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    auto red = solid({255, 0, 0});
    const std::vector<std::byte> red_bytes(red.bytes().begin(), red.bytes().end());
    f.takeShot(std::move(red));
    f.advance(2s);
    f.takeShot(solid({0, 0, 255}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    std::vector<std::string> parts;
    for (const auto &name : f.storage.kept)
    {
        parts.push_back(name.part);
        REQUIRE(name.session_id == "duo");
    }
    REQUIRE(parts == std::vector<std::string>{"shot-1", "shot-2", "collage"});
    REQUIRE(f.storage.bytes.front() == red_bytes);
    REQUIRE(Pbox::readJpegSize(f.storage.bytes.back()) == Pbox::Size{1772, 1181});
}

TEST_CASE("a shot's RAW reaches the session with its JPEG", "[collage][storage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.advance(3s);
    REQUIRE(f.camera.pendingCaptures() == 1);
    f.camera.completeCapture(Pbox::CameraPhoto{
        .jpeg = solid({255, 0, 0}),
        .raw = Pbox::RawPhoto{Pbox::EncodedImage{std::vector<std::byte>(4, std::byte{0x52})}, "CR3"}});
    f.settle();
    f.advance(2s);
    f.takeShot(solid({0, 0, 255}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    REQUIRE(f.storage.kept.front().part == "shot-1");
    REQUIRE(f.storage.raw_extensions == std::vector<std::optional<std::string>>{"CR3", std::nullopt, std::nullopt});
    REQUIRE(f.storage.kept.back().part == "collage");
    // The stored shot is the camera's JPEG, never its RAW.
    const auto captured = solid({255, 0, 0});
    const auto expected = captured.bytes();
    REQUIRE(f.storage.bytes.front() == std::vector<std::byte>(expected.begin(), expected.end()));
}

TEST_CASE("shots of an aborted collage are kept", "[collage][storage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.camera.setHealth(Pbox::DeviceHealth::Error);
    f.settle();
    f.advance(31s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.storage.kept.size() == 1);
    REQUIRE(f.storage.kept.front().part == "shot-1");
}

TEST_CASE("each shot lands in its own slot", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic, {1772, 1181})};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.takeShot(solid({0, 255, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    const auto &collage = f.previews.back().image;
    REQUIRE(collage.size() == Pbox::Size{1772, 1181});
    const auto first = pixelAt(collage, 472, 590);
    const auto second = pixelAt(collage, 1299, 590);
    REQUIRE(first.r > 200);
    REQUIRE(first.g < 60);
    REQUIRE(second.g > 200);
    REQUIRE(second.r < 60);
}

TEST_CASE("manual mode waits for a press before each shot", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Manual)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForPress);
    REQUIRE(f.last().session.countdown_remaining == 0);
    f.advance(20s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForPress);
    REQUIRE(f.camera.pendingCaptures() == 0);

    f.photobox.press();
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.shot == 2);
    f.takeShot(solid({0, 255, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
}

TEST_CASE("manual mode gives up when nobody presses", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Manual)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForPress);
    f.advance(59s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForPress);
    f.advance(1s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("a press is ignored outside the waiting screen", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Manual)};
    f.photobox.press();
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Idle);
    f.start();
    f.photobox.press();
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.countdown_remaining == 3);
}

TEST_CASE("a failed shot is repeated once", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.advance(3s);
    f.camera.failCapture(std::make_exception_ptr(std::runtime_error{"autofocus failed"}));
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.shot == 2);
    REQUIRE(f.last().session.countdown_remaining == 3);
    f.takeShot(solid({0, 255, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
}

TEST_CASE("a second failure on the same shot ends the session", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        f.advance(3s);
        f.camera.failCapture(std::make_exception_ptr(std::runtime_error{"autofocus failed"}));
        f.settle();
    }
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("a photo that cannot be decoded counts as a failed shot", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(Pbox::EncodedImage{std::vector<std::byte>(100, std::byte{0x42})});
    // The first failure of a shot is repeated, so the same shot counts down again.
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.shot == 1);
    REQUIRE(f.previews.empty());
}

TEST_CASE("a camera that does not answer counts as a failed shot", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.advance(3s);
    f.advance(10s);
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.shot == 1);
}

TEST_CASE("the camera dropping out on the last shot is waited for", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.advance(3s);
    REQUIRE(f.last().screen == GuestScreen::Capturing);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    REQUIRE(f.last().session.shot_preview_ids.size() == 1);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.shot == 2);
    REQUIRE(f.last().session.shot_preview_ids.size() == 1);
    f.takeShot(solid({0, 255, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
}

TEST_CASE("settings changed during assembly apply afterwards", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.takeShot(solid({0, 255, 0}));
    f.core.advanceBy(2s);
    f.core.runReady();
    REQUIRE(f.last().screen == GuestScreen::Processing);
    f.photobox.configure({.sessions = {{.id = "single", .name = "Einzelfoto"}}});
    f.core.runReady();
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    REQUIRE(f.last().sessions.front().id == "duo");
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().sessions.front().id == "single");
}

TEST_CASE("shutting down during assembly completes", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.takeShot(solid({0, 255, 0}));
    f.core.advanceBy(2s);
    f.core.runReady();
    REQUIRE(f.last().screen == GuestScreen::Processing);
    const auto previews_before = f.previews.size();
    f.shutdown();
    REQUIRE(f.previews.size() == previews_before);
}

TEST_CASE("a failed render ends the session quietly", "[collage]")
{
    auto plan = twoSlotPlan(Pbox::CaptureMode::Automatic);
    plan.slots.front().id = "nope";
    Pbox::PhotoboxConfig config{.sessions = {{.id = "duo", .name = "Collage"}}, .preview_size = {320, 240}};
    config.session_types.emplace("duo", Pbox::collageSession(std::move(plan)));
    Fixture f{std::move(config)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    f.takeShot(solid({0, 255, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("single sessions report one shot", "[collage]")
{
    Fixture f{Pbox::Testing::withSingleSessions({.sessions = {{.id = "duo", .name = "Einzelfoto"}}})};
    f.start();
    REQUIRE(f.last().session.shot == 1);
    REQUIRE(f.last().session.shots == 1);
    f.takeShot(solid({255, 0, 0}));
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    REQUIRE(f.last().session.shot_preview_ids.empty());
}

TEST_CASE("a camera lost while waiting for the next press is waited for", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Manual)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForPress);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.settle();
    f.photobox.press();
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    REQUIRE(f.last().session.shot == 2);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    f.takeShot(solid({0, 255, 0}));
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Presentation);
}

TEST_CASE("a camera lost while a photo is shown is waited for before the next one", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.takeShot(solid({255, 0, 0}));
    REQUIRE(f.last().screen == GuestScreen::ShotPreview);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    REQUIRE_FALSE(f.last().session.preview_id.has_value());
    REQUIRE(f.camera.pendingCaptures() == 0);
    // It is not the camera's fault if it stays away, so the wait has a deadline like any other.
    f.advance(30s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("a camera lost while the photo is decoded keeps the photo", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.advance(3s);
    f.camera.completeCapture(solid({255, 0, 0}));
    // The photo has reached the core and waits on the workers to be decoded.
    f.core.runReady();
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.core.runReady();
    REQUIRE(f.last().screen == GuestScreen::Capturing);
    f.settle();
    REQUIRE(f.last().screen == GuestScreen::ShotPreview);
    REQUIRE(f.last().session.shot_preview_ids.size() == 1);
}

TEST_CASE("shutting down while a photo is decoded shows no preview", "[collage]")
{
    Fixture f{collageConfig(Pbox::CaptureMode::Automatic)};
    f.start();
    f.advance(3s);
    f.camera.completeCapture(solid({255, 0, 0}));
    // The photo has reached the core and waits on the workers to be decoded.
    f.core.runReady();
    REQUIRE(f.last().screen == GuestScreen::Capturing);
    f.shutdown();
    // A stop stays a stop, so the screen never gets a preview of the photo.
    REQUIRE(f.previews.empty());
    REQUIRE(f.last().screen == GuestScreen::Capturing);
}
