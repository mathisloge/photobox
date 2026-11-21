// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/Sessions.hpp>
#include <Pbox/Testing/TestBuzzer.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <Pbox/Testing/TestPrinter.hpp>
#include <Pbox/Testing/TestShare.hpp>
#include <Pbox/Testing/TestStorage.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;
using Pbox::GuestScreen;

namespace
{
// Owns everything a session needs and records what guests would have seen.
struct Fixture
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{manual.runtime(),
                            {.camera = camera},
                            Pbox::Testing::withSingleSessions(
                                {.sessions = {{.id = "single", .name = "Einzelfoto", .color_rgb = 0xC2185B}}})};
    std::vector<Pbox::GuestState> states;
    std::vector<Pbox::Preview> previews;

    Fixture()
    {
        photobox.addObserver([this](const Pbox::GuestState &state) { states.push_back(state); });
        photobox.setPreviewObserver([this](Pbox::Preview preview) { previews.push_back(std::move(preview)); });
        manual.executor.runReady();
    }

    Fixture(const Fixture &) = delete;
    Fixture &operator=(const Fixture &) = delete;
    Fixture(Fixture &&) = delete;
    Fixture &operator=(Fixture &&) = delete;

    ~Fixture()
    {
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
    }

    const Pbox::GuestState &last() const
    {
        return states.back();
    }

    void start()
    {
        photobox.startSession("single");
        manual.executor.runReady();
    }

    void advance(std::chrono::milliseconds duration)
    {
        manual.executor.advanceBy(duration);
    }
};

Pbox::EncodedImage cameraPhoto()
{
    return Pbox::encodeJpeg(Pbox::makeTestPattern({3000, 2000}, 1).view());
}

// One session from the start to the idle screen. Returns what it presented.
std::uint64_t wholeSession(Fixture &f)
{
    f.start();
    f.advance(3s);
    f.camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({300, 200}, 1).view()));
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    const auto presented = f.last().session.preview_id.value();
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    return presented;
}

Pbox::PhotoboxConfig eventConfig(std::string event_id)
{
    auto config = Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}});
    config.event_id = std::move(event_id);
    return config;
}
} // namespace

TEST_CASE("starts idle and lists the sessions", "[photobox]")
{
    Fixture f;
    REQUIRE(f.states.size() == 1);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().sessions.size() == 1);
    REQUIRE(f.last().camera_health == Pbox::DeviceHealth::Ok);

    // A full cycle touches every place that publishes.
    f.start();
    f.advance(3s);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    for (std::size_t i = 1; i < f.states.size(); ++i)
    {
        REQUIRE(f.states[i].revision == f.states[i - 1].revision + 1);
    }
}

TEST_CASE("a session counts down once per second and then captures", "[photobox]")
{
    Fixture f;
    f.start();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().active_session == "single");
    REQUIRE(f.last().session.countdown_remaining == 3);
    f.advance(1s);
    REQUIRE(f.last().session.countdown_remaining == 2);
    f.advance(1s);
    REQUIRE(f.last().session.countdown_remaining == 1);
    REQUIRE(f.camera.pendingCaptures() == 0);
    f.advance(1s);
    REQUIRE(f.last().screen == GuestScreen::Capturing);
    REQUIRE(f.camera.pendingCaptures() == 1);
}

TEST_CASE("a finished capture shows a scaled preview and then returns to idle", "[photobox]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();

    REQUIRE(f.previews.size() == 1);
    REQUIRE(f.previews[0].image.size() == Pbox::Size{2250, 1500});
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    REQUIRE(f.last().session.preview_id == f.previews[0].capture_id);

    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE_FALSE(f.last().session.preview_id.has_value());
    REQUIRE_FALSE(f.last().active_session.has_value());
}

TEST_CASE("the preview arrives before the state that names it", "[photobox]")
{
    Fixture f;
    std::vector<bool> preview_known_when_named;
    f.photobox.addObserver([&](const Pbox::GuestState &state) {
        if (state.session.preview_id.has_value())
        {
            preview_known_when_named.push_back(not f.previews.empty() and
                                               f.previews.back().capture_id == *state.session.preview_id);
        }
    });
    f.start();
    f.advance(3s);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    REQUIRE(preview_known_when_named == std::vector{true});
}

TEST_CASE("a second start request during a countdown is ignored", "[photobox]")
{
    Fixture f;
    f.start();
    f.advance(1s);
    const auto revision = f.last().revision;
    f.start();
    REQUIRE(f.last().revision == revision);
    REQUIRE(f.last().session.countdown_remaining == 2);
    f.advance(1s);
    REQUIRE(f.last().session.countdown_remaining == 1);
    f.advance(1s);
    REQUIRE(f.camera.pendingCaptures() == 1);
}

TEST_CASE("an unknown session id is ignored", "[photobox]")
{
    Fixture f;
    f.photobox.startSession("nope");
    f.manual.executor.runReady();
    REQUIRE(f.states.size() == 1);
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("a camera that never answers times out back to idle", "[photobox]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    REQUIRE(f.camera.pendingCaptures() == 1);
    f.advance(10s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.camera.pendingCaptures() == 0);
}

TEST_CASE("a capture error returns to idle", "[photobox]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.failCapture(std::make_exception_ptr(std::runtime_error{"lens cap"}));
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.previews.empty());
}

TEST_CASE("invalid JPEG bytes return to idle", "[photobox]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.completeCapture(Pbox::EncodedImage{std::vector<std::byte>(100, std::byte{0x42})});
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.previews.empty());
}

TEST_CASE("shutting down mid-countdown is clean", "[photobox]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    int calls_after_shutdown{0};
    bool shut_down{false};
    {
        Pbox::Photobox photobox{
            manual.runtime(),
            {.camera = camera},
            Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
        photobox.addObserver([&](const Pbox::GuestState &) {
            if (shut_down)
            {
                ++calls_after_shutdown;
            }
        });
        photobox.startSession("single");
        manual.executor.advanceBy(1s);
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
        shut_down = true;
        REQUIRE(manual.executor.pendingTimers() == 0);
    }
    // Running on after destruction would expose any work that still refers to the box.
    manual.executor.advanceBy(10s);
    REQUIRE(calls_after_shutdown == 0);
}

TEST_CASE("shutting down during a capture stops the camera", "[photobox]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    {
        Pbox::Photobox photobox{
            manual.runtime(),
            {.camera = camera},
            Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
        photobox.startSession("single");
        manual.executor.advanceBy(3s);
        REQUIRE(camera.pendingCaptures() == 1);
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
    }
    REQUIRE(camera.pendingCaptures() == 0);
    REQUIRE(manual.executor.pendingTimers() == 0);
}

TEST_CASE("a camera that gives up on its own returns to idle", "[photobox]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.abandonCapture();
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.previews.empty());
}

TEST_CASE("a camera that refuses the capture returns to idle", "[photobox]")
{
    Fixture f;
    f.camera.refuseNextCapture();
    f.start();
    f.advance(3s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.camera.pendingCaptures() == 0);
}

TEST_CASE("a new session can start after every way a session ends", "[photobox]")
{
    Fixture f;
    const auto expect_restart = [&] {
        REQUIRE(f.last().screen == GuestScreen::Idle);
        f.start();
        REQUIRE(f.last().screen == GuestScreen::Countdown);
        f.advance(3s);
        REQUIRE(f.camera.pendingCaptures() == 1);
    };

    f.start();
    f.advance(3s);
    f.advance(10s); // timeout
    expect_restart();

    f.camera.failCapture(std::make_exception_ptr(std::runtime_error{"lens cap"}));
    f.manual.executor.runReady();
    expect_restart();

    f.camera.abandonCapture();
    f.manual.executor.runReady();
    expect_restart();

    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    f.advance(6s);
    expect_restart();

    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
}

TEST_CASE("a session cannot start while the camera is not ready", "[photobox][recovery]")
{
    Fixture f;
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    f.start();
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().camera_health == Pbox::DeviceHealth::Connecting);
}

TEST_CASE("losing the camera during the countdown waits and then counts down again", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.advance(1s);
    REQUIRE(f.last().session.countdown_remaining == 2);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    REQUIRE(f.last().session.countdown_remaining == 2);
    f.advance(5s);
    REQUIRE(f.last().session.countdown_remaining == 2);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().session.countdown_remaining == 3);
    f.advance(2s);
    REQUIRE(f.last().session.countdown_remaining == 1);
    f.advance(1s);
    REQUIRE(f.last().screen == GuestScreen::Capturing);
}

TEST_CASE("losing the camera during a capture asks again after the reconnect", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    REQUIRE(f.camera.pendingCaptures() == 1);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    REQUIRE(f.camera.pendingCaptures() == 0);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    f.advance(3s);
    REQUIRE(f.last().screen == GuestScreen::Capturing);
    REQUIRE(f.camera.pendingCaptures() == 1);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    REQUIRE(f.previews.size() == 1);
}

TEST_CASE("a capture timeout does not fire while waiting for the camera", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    f.advance(20s);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.manual.executor.runReady();
    f.advance(3s);
    REQUIRE(f.last().screen == GuestScreen::Capturing);
    REQUIRE(f.camera.pendingCaptures() == 1);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
}

TEST_CASE("a camera that does not come back ends the session", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    f.advance(29s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    f.advance(1s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.manual.executor.runReady();
    f.start();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
}

TEST_CASE("a camera that keeps dropping out still ends the session in time", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    int rounds{0};
    // Every round loses the camera during the capture and gets it back 5 s later.
    while (f.last().screen != GuestScreen::Idle and rounds < 10)
    {
        f.camera.setHealth(Pbox::DeviceHealth::Connecting);
        f.manual.executor.runReady();
        f.advance(5s);
        f.camera.setHealth(Pbox::DeviceHealth::Ok);
        f.manual.executor.runReady();
        f.advance(3s);
        ++rounds;
    }
    REQUIRE(f.last().screen == GuestScreen::Idle);
    // The deadline is 30 s after the first loss. The fourth round gets the
    // camera back just before it, so the loss in the fifth round ends the session.
    REQUIRE(rounds == 5);
}

TEST_CASE("each shot gets the full recovery time", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    f.advance(20s);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.manual.executor.runReady();
    f.advance(3s);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);

    // The next session starts with a fresh deadline, not the one left over.
    f.start();
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    f.advance(25s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("health changes are published", "[photobox][recovery]")
{
    Fixture f;
    REQUIRE(f.last().camera_health == Pbox::DeviceHealth::Ok);
    const auto before = f.last().revision;
    f.camera.setHealth(Pbox::DeviceHealth::Error);
    f.manual.executor.runReady();
    REQUIRE(f.last().camera_health == Pbox::DeviceHealth::Error);
    REQUIRE(f.last().revision == before + 1);
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.manual.executor.runReady();
    REQUIRE(f.last().camera_health == Pbox::DeviceHealth::Ok);
    REQUIRE(f.last().revision == before + 2);
}

TEST_CASE("losing the camera during the preview keeps the preview", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("a late photo from a stopped capture attempt is ignored", "[photobox][recovery]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    // The camera loss is queued first, then the photo arrives. When the core
    // gets to the photo, its attempt is already over.
    f.camera.setHealth(Pbox::DeviceHealth::Connecting);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
    REQUIRE(f.previews.empty());
    f.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.manual.executor.runReady();
    f.advance(3s);
    REQUIRE(f.camera.pendingCaptures() == 1);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    REQUIRE(f.previews.size() == 1);
}

TEST_CASE("a photo that arrived before the camera was lost is kept", "[photobox][recovery]")
{
    Pbox::Testing::ManualExecutor core;
    Pbox::Testing::ManualExecutor workers;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{
        Pbox::Runtime{.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}},
        {.camera = camera},
        Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
    std::vector<Pbox::Preview> previews;
    std::optional<GuestScreen> screen;
    photobox.setPreviewObserver([&](Pbox::Preview preview) { previews.push_back(std::move(preview)); });
    photobox.addObserver([&](const Pbox::GuestState &state) { screen = state.screen; });
    photobox.startSession("single");
    core.advanceBy(3s);
    camera.completeCapture(cameraPhoto());
    core.runReady();
    // The decode is waiting on the workers when the camera goes away.
    camera.setHealth(Pbox::DeviceHealth::Connecting);
    core.runReady();
    workers.runReady();
    core.runReady();
    // The photo was already taken, so losing the camera now must not cost the guest that photo.
    REQUIRE(previews.size() == 1);
    REQUIRE(screen == GuestScreen::Presentation);
    Pbox::Testing::drive(core, photobox.shutdown());
}

TEST_CASE("a stale attempt does not touch the camera", "[photobox][recovery]")
{
    Fixture f;
    // The camera is lost while the countdown's last tick starts the capture,
    // before the attempt itself runs. A refusing camera must not end the wait.
    f.photobox.addObserver([&](const Pbox::GuestState &state) {
        f.states.push_back(state);
        if (state.screen == GuestScreen::Capturing)
        {
            f.camera.setHealth(Pbox::DeviceHealth::Connecting);
        }
    });
    f.camera.refuseNextCapture();
    f.start();
    f.advance(3s);
    REQUIRE(f.last().screen == GuestScreen::WaitingForCamera);
}

TEST_CASE("the capture attempt resumes on the core after decoding on the workers", "[photobox][coroutine]")
{
    Pbox::Testing::ManualExecutor core;
    Pbox::Testing::ManualExecutor workers;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{
        Pbox::Runtime{.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}},
        {.camera = camera},
        Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
    std::vector<Pbox::Preview> previews;
    photobox.setPreviewObserver([&](Pbox::Preview preview) { previews.push_back(std::move(preview)); });
    photobox.startSession("single");
    core.advanceBy(3s);
    REQUIRE(camera.pendingCaptures() == 1);
    camera.completeCapture(cameraPhoto());
    // The photo is handed back to the core first, before any decoding starts.
    REQUIRE(workers.runReady() == 0);
    core.runReady();
    REQUIRE(workers.runReady() > 0);
    // The decode ran on the workers. Everything after it belongs to the core.
    REQUIRE(previews.empty());
    core.runReady();
    REQUIRE(previews.size() == 1);
    Pbox::Testing::drive(core, photobox.shutdown());
}

TEST_CASE("new settings apply at once while idle", "[photobox][configure]")
{
    Fixture f;
    f.photobox.configure(
        Pbox::Testing::withSingleSessions({.sessions = {{.id = "a", .name = "A"}, {.id = "b", .name = "B"}}}));
    f.manual.executor.runReady();
    REQUIRE(f.last().sessions.size() == 2);
    REQUIRE(f.last().sessions[0].id == "a");
    REQUIRE(f.last().sessions[1].id == "b");
    f.photobox.startSession("b");
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Countdown);
    REQUIRE(f.last().active_session == "b");
}

TEST_CASE("a running session keeps its settings", "[photobox][configure]")
{
    Fixture f;
    f.start();
    f.advance(1s);
    f.photobox.configure(
        Pbox::Testing::withSingleSessions({.sessions = {{.id = "other", .name = "Other"}}, .countdown = 10s}));
    f.manual.executor.runReady();
    // The guest still sees the session they started, with its old countdown.
    REQUIRE(f.last().sessions.front().id == "single");
    REQUIRE(f.last().session.countdown_remaining == 2);
    f.advance(2s);
    REQUIRE(f.last().screen == GuestScreen::Capturing);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Presentation);
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().sessions.size() == 1);
    REQUIRE(f.last().sessions.front().id == "other");

    f.photobox.startSession("other");
    f.manual.executor.runReady();
    REQUIRE(f.last().session.countdown_remaining == 10);
}

TEST_CASE("only the newest pending settings apply", "[photobox][configure]")
{
    Fixture f;
    f.start();
    f.photobox.configure(Pbox::Testing::withSingleSessions({.sessions = {{.id = "first", .name = "First"}}}));
    f.photobox.configure(Pbox::Testing::withSingleSessions({.sessions = {{.id = "second", .name = "Second"}}}));
    f.manual.executor.runReady();
    f.advance(3s);
    f.camera.completeCapture(cameraPhoto());
    f.manual.executor.runReady();
    f.advance(6s);
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().sessions.size() == 1);
    REQUIRE(f.last().sessions.front().id == "second");
}

TEST_CASE("a session removed by new settings cannot start", "[photobox][configure]")
{
    Fixture f;
    f.photobox.configure(Pbox::Testing::withSingleSessions({.sessions = {{.id = "other", .name = "Other"}}}));
    f.manual.executor.runReady();
    f.start();
    REQUIRE(f.last().screen == GuestScreen::Idle);
}

TEST_CASE("settings changed during a failed session apply when it ends", "[photobox][configure]")
{
    Fixture f;
    f.start();
    f.photobox.configure(Pbox::Testing::withSingleSessions({.sessions = {{.id = "other", .name = "Other"}}}));
    f.manual.executor.runReady();
    f.advance(3s);
    f.camera.failCapture(std::make_exception_ptr(std::runtime_error{"no photo"}));
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().sessions.front().id == "other");
}

namespace
{
// A session that only records what the box tells it, so the tests see the box's side of the contract.
struct ProbeLog
{
    std::vector<std::string> calls;
    bool destroyed{false};
    /// What press() returns.
    bool press_means_something{true};
    /// A press that means something ends the session.
    bool press_finishes{true};
    /// makeWay() throws instead of answering.
    bool make_way_throws{false};
    /// The session cannot be created, as with a broken template.
    bool start_fails{false};
    /// A presenting session makes way for another one.
    bool presenting{false};
    /// Copies the session orders when a press ends it.
    std::optional<int> print_copies{};
    bool could_print{false};
    /// The session keeps a photo under this part when it starts.
    std::optional<std::string> keep_part{};
    /// What keep() handed back.
    std::optional<std::vector<std::byte>> kept_back{};
    /// The session keeps these parts one after another when it starts.
    std::vector<std::string> keep_parts{};
    /// It shows the presentation once those are kept.
    bool present_after_keeping{false};
};

struct Nothing
{
    void operator()() const noexcept
    {}
};

class ProbeSession final : public Pbox::Session
{
  public:
    ProbeSession(Pbox::SessionContext &context, ProbeLog &log, std::string id)
        : context_{context}
        , log_{log}
        , id_{std::move(id)}
    {}
    ~ProbeSession() override
    {
        log_.destroyed = true;
    }

    void start() override
    {
        record("start");
        log_.could_print = context_.canPrint();
        if (log_.keep_part.has_value())
        {
            context_.run(keepPhoto());
        }
        context_.publish({.screen = GuestScreen::WaitingForPress});
        if (not log_.keep_parts.empty())
        {
            context_.run(keepAll());
        }
        context_.run(longWork());
    }
    bool press() override
    {
        record("press");
        if (not log_.press_means_something)
        {
            return false;
        }
        if (log_.print_copies.has_value())
        {
            context_.print({.image = Pbox::EncodedImage{std::vector<std::byte>(3, std::byte{0x42})},
                            .copies = *log_.print_copies});
        }
        if (log_.press_finishes)
        {
            context_.finish();
        }
        return true;
    }
    bool makeWay() override
    {
        record("makeWay");
        if (log_.make_way_throws)
        {
            throw std::runtime_error{"lost its print job"};
        }
        if (not log_.presenting)
        {
            return false;
        }
        context_.finish();
        return true;
    }
    void cameraLost() override
    {
        record("lost");
    }
    void cameraBack() override
    {
        record("back");
    }

  private:
    stdexec::task<void> keepPhoto()
    {
        auto image = co_await context_.keep(
            Pbox::EncodedImage{std::vector<std::byte>(5, std::byte{0x17})}, std::nullopt, *log_.keep_part);
        const auto bytes = image.bytes();
        log_.kept_back.emplace(bytes.begin(), bytes.end());
    }

    stdexec::task<void> keepAll()
    {
        for (const auto &part : log_.keep_parts)
        {
            co_await context_.keep(Pbox::EncodedImage{std::vector<std::byte>(5, std::byte{0x17})}, std::nullopt, part);
        }
        if (log_.present_after_keeping)
        {
            context_.publish({.screen = GuestScreen::Presentation});
        }
    }

    // Holds a stop callback on the session's own stop token while it waits, as
    // a capture does. Its frame is destroyed after the stop, so the session's
    // stop source must still exist then. Address sanitizer checks that.
    stdexec::task<void> longWork()
    {
        auto token = co_await stdexec::read_env(stdexec::get_stop_token);
        const stdexec::stop_callback_for_t<decltype(token), Nothing> guard{token, Nothing{}};
        co_await context_.runtime().core.schedule_after(std::chrono::hours{1});
    }

    void record(std::string_view call)
    {
        log_.calls.push_back(std::format("{}:{}", id_, call));
    }

    Pbox::SessionContext &context_;
    ProbeLog &log_;
    std::string id_;
};

Pbox::PhotoboxConfig probeConfig(ProbeLog &log, const std::vector<std::string> &ids = {"probe"})
{
    Pbox::PhotoboxConfig config;
    for (const auto &id : ids)
    {
        config.sessions.push_back({.id = id, .name = id});
        config.session_types.emplace(id, [&log, id](Pbox::SessionContext &context) -> std::unique_ptr<Pbox::Session> {
            if (log.start_fails)
            {
                throw std::runtime_error{"broken template"};
            }
            return std::make_unique<ProbeSession>(context, log, id);
        });
    }
    return config;
}

constexpr std::string_view kWifiJoin = "WIFI:T:nopass;S:Photobox;;";

Pbox::PhotoboxConfig withWifi(Pbox::PhotoboxConfig config)
{
    config.wifi_join = std::string{kWifiJoin};
    return config;
}

constexpr auto kSessionStart = std::chrono::sys_days{std::chrono::year{2026} / 11 / 14} + std::chrono::hours{20} +
                               std::chrono::minutes{15} + std::chrono::seconds{3};

// Two probe sessions, "a" and "b", and a printer the test answers by hand.
struct ProbeBox
{
    explicit ProbeBox(bool with_printer = true, bool with_storage = true, bool with_share = true)
        : photobox{manual.runtime(),
                   {.camera = camera,
                    .services = {.printer = with_printer ? &printer : nullptr,
                                 .storage = with_storage ? &storage : nullptr,
                                 .share = with_share ? &share : nullptr},
                    .wall_clock = [] { return kSessionStart; }},
                   withWifi(probeConfig(log, {"a", "b"}))}
    {
        photobox.addObserver([this](const Pbox::GuestState &state) { states.push_back(state); });
        manual.executor.runReady();
    }
    ProbeBox(const ProbeBox &) = delete;
    ProbeBox &operator=(const ProbeBox &) = delete;
    ProbeBox(ProbeBox &&) = delete;
    ProbeBox &operator=(ProbeBox &&) = delete;
    ~ProbeBox()
    {
        shutDown();
    }

    void shutDown()
    {
        if (not std::exchange(shut_down, true))
        {
            Pbox::Testing::drive(manual.executor, photobox.shutdown());
        }
    }

    void run(auto command)
    {
        command(photobox);
        manual.executor.runReady();
    }

    bool sawIdleSince(std::size_t first_state) const
    {
        return std::ranges::any_of(states | std::views::drop(first_state),
                                   [](const Pbox::GuestState &state) { return state.screen == GuestScreen::Idle; });
    }

    ProbeLog log;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Testing::TestStorage storage;
    Pbox::Testing::TestShare share;
    Pbox::Photobox photobox;
    std::vector<Pbox::GuestState> states;
    bool shut_down{false};
};
} // namespace

TEST_CASE("presses and camera health reach the running session", "[photobox][session]")
{
    ProbeLog log;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, probeConfig(log)};
    std::vector<Pbox::GuestState> states;
    photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
    manual.executor.runReady();
    photobox.press();
    manual.executor.runReady();
    REQUIRE(log.calls.empty());

    photobox.startSession("probe");
    manual.executor.runReady();
    REQUIRE(states.back().screen == GuestScreen::WaitingForPress);
    camera.setHealth(Pbox::DeviceHealth::Connecting);
    manual.executor.runReady();
    camera.setHealth(Pbox::DeviceHealth::Ok);
    manual.executor.runReady();
    photobox.press();
    manual.executor.runReady();
    REQUIRE(log.calls == std::vector<std::string>{"probe:start", "probe:lost", "probe:back", "probe:press"});
    REQUIRE(states.back().screen == GuestScreen::Idle);
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("a finished session lives until its work is done", "[photobox][session]")
{
    ProbeLog log;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, probeConfig(log)};
    manual.executor.runReady();
    photobox.startSession("probe");
    manual.executor.runReady();
    photobox.press();
    manual.executor.runReady();
    // The hour-long wait was stopped, so the session could go once its coroutine was gone.
    REQUIRE(log.destroyed);
    REQUIRE(manual.executor.pendingTimers() == 0);
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("shutting down stops a running session's work", "[photobox][session]")
{
    ProbeLog log;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, probeConfig(log)};
    manual.executor.runReady();
    photobox.startSession("probe");
    manual.executor.runReady();
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
    REQUIRE(log.destroyed);
}

TEST_CASE("a session that cannot start leaves the box idle", "[photobox][session]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::PhotoboxConfig config{.sessions = {{.id = "broken", .name = "Broken"}}};
    config.session_types.emplace("broken", [](Pbox::SessionContext &) -> std::unique_ptr<Pbox::Session> {
        throw std::runtime_error{"no template"};
    });
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, std::move(config)};
    std::vector<Pbox::GuestState> states;
    photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
    manual.executor.runReady();
    photobox.startSession("broken");
    manual.executor.runReady();
    photobox.press();
    manual.executor.runReady();
    REQUIRE(states.back().screen == GuestScreen::Idle);
    REQUIRE_FALSE(states.back().active_session.has_value());
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("a session without a type cannot start", "[photobox][session]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, {.sessions = {{.id = "nothing", .name = "Nothing"}}}};
    std::vector<Pbox::GuestState> states;
    photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
    manual.executor.runReady();
    photobox.startSession("nothing");
    manual.executor.runReady();
    REQUIRE(states.back().screen == GuestScreen::Idle);
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("a start makes way for a presenting session", "[photobox][input]")
{
    ProbeBox box;
    box.log.presenting = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    const auto before = box.states.size();
    box.run([](auto &photobox) { photobox.startSession("b"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"a:start", "a:makeWay", "b:start"});
    REQUIRE(box.states.back().active_session == "b");
    REQUIRE_FALSE(box.sawIdleSince(before));
}

TEST_CASE("a busy session is not interrupted", "[photobox][input]")
{
    ProbeBox box;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.startSession("b"); });
    box.run([](auto &photobox) { photobox.trigger("b"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"a:start", "a:makeWay", "a:makeWay"});
    REQUIRE(box.states.back().active_session == "a");
}

TEST_CASE("the own buzzer presses first", "[photobox][input]")
{
    ProbeBox box;
    box.log.press_finishes = false;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.trigger("a"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"a:start", "a:press"});
    REQUIRE(box.states.back().active_session == "a");
    REQUIRE(box.states.back().screen == GuestScreen::WaitingForPress);
}

TEST_CASE("the own buzzer does not start again while the camera is away", "[photobox][input]")
{
    ProbeBox box;
    box.log.press_means_something = false;
    box.log.presenting = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.camera.setHealth(Pbox::DeviceHealth::Error);
    box.manual.executor.runReady();
    box.run([](auto &photobox) { photobox.trigger("a"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"a:start", "a:lost", "a:press"});
}

TEST_CASE("a session that throws while making way keeps the box working", "[photobox][input]")
{
    ProbeBox box;
    box.log.make_way_throws = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.startSession("b"); });
    REQUIRE(box.states.back().active_session == "a");
    // Later sessions still end on Idle, so the failed hand-over left nothing behind.
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    box.log.make_way_throws = false;
    box.run([](auto &photobox) { photobox.startSession("b"); });
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
}

TEST_CASE("a hand-over to a session that cannot start ends on Idle once", "[photobox][input]")
{
    ProbeBox box;
    box.log.presenting = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.log.start_fails = true;
    const auto before = box.states.size();
    box.run([](auto &photobox) { photobox.trigger("b"); });
    REQUIRE(box.states.size() == before + 1);
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    REQUIRE_FALSE(box.states.back().active_session.has_value());
}

TEST_CASE("the own buzzer starts again when the press means nothing", "[photobox][input]")
{
    ProbeBox box;
    box.log.press_means_something = false;
    box.log.presenting = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    const auto before = box.states.size();
    box.run([](auto &photobox) { photobox.trigger("a"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"a:start", "a:press", "a:makeWay", "a:start"});
    REQUIRE(box.states.back().active_session == "a");
    REQUIRE_FALSE(box.sawIdleSince(before));
}

TEST_CASE("a buzzer starts its session while idle", "[photobox][input]")
{
    ProbeBox box;
    box.run([](auto &photobox) { photobox.trigger("b"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"b:start"});
}

TEST_CASE("no start while the camera is away, not even through a buzzer", "[photobox][input]")
{
    ProbeBox box;
    box.log.presenting = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.camera.setHealth(Pbox::DeviceHealth::Error);
    box.manual.executor.runReady();
    box.run([](auto &photobox) { photobox.trigger("b"); });
    box.run([](auto &photobox) { photobox.startSession("b"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"a:start", "a:lost"});
}

TEST_CASE("print jobs outlive their session", "[photobox][print]")
{
    ProbeBox box;
    box.log.print_copies = 2;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.log.could_print);
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    REQUIRE(box.log.destroyed);
    REQUIRE(box.printer.pendingJobs() == 1);
    REQUIRE(box.printer.oldestJob().copies == 2);
    REQUIRE(box.printer.oldestJob().image.bytes().size() == 3);
    const auto states = box.states.size();
    box.printer.completeJob();
    box.manual.executor.runReady();
    REQUIRE(box.states.size() == states);
}

TEST_CASE("a failed print job leaves the box running", "[photobox][print]")
{
    ProbeBox box;
    box.log.print_copies = 1;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    box.printer.failJob(std::make_exception_ptr(std::runtime_error{"out of paper"}));
    box.manual.executor.runReady();
    box.run([](auto &photobox) { photobox.startSession("b"); });
    REQUIRE(box.states.back().active_session == "b");
}

TEST_CASE("a printer that refuses a job leaves the box running", "[photobox][print]")
{
    ProbeBox box;
    box.log.print_copies = 1;
    box.printer.refuseNextJob();
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    REQUIRE(box.printer.pendingJobs() == 0);
}

TEST_CASE("shutdown stops a job that is still being sent", "[photobox][print]")
{
    ProbeBox box;
    box.log.print_copies = 1;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.printer.pendingJobs() == 1);
    box.shutDown();
    REQUIRE(box.printer.pendingJobs() == 0);
}

TEST_CASE("without a printer nothing can print", "[photobox][print]")
{
    ProbeBox box{false};
    box.log.print_copies = 1;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE_FALSE(box.log.could_print);
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    REQUIRE(box.printer.pendingJobs() == 0);
}

TEST_CASE("a kept photo carries the session and its start", "[photobox][storage]")
{
    ProbeBox box;
    box.log.keep_part = "photo";
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.storage.kept ==
            std::vector<Pbox::PhotoName>{{.session_id = "a", .started = kSessionStart, .part = "photo"}});
    REQUIRE(box.log.kept_back == std::vector<std::byte>(5, std::byte{0x17}));
}

TEST_CASE("a single photo keeps its RAW", "[photobox][storage]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestStorage storage;
    Pbox::Photobox photobox{manual.runtime(),
                            {.camera = camera, .services = {.storage = &storage}},
                            Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
    manual.executor.runReady();
    photobox.startSession("single");
    manual.executor.runReady();
    manual.executor.advanceBy(3s);
    camera.completeCapture(Pbox::CameraPhoto{
        .jpeg = cameraPhoto(),
        .raw = Pbox::RawPhoto{Pbox::EncodedImage{std::vector<std::byte>(4, std::byte{0x52})}, "CR3"}});
    manual.executor.runReady();
    REQUIRE(storage.raw_extensions.size() == 1);
    REQUIRE(storage.raw_extensions.front() == "CR3");
    REQUIRE(storage.raw_bytes.front() == std::vector<std::byte>(4, std::byte{0x52}));
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("without storage the photo comes straight back", "[photobox][storage]")
{
    ProbeBox box{true, false};
    box.log.keep_part = "photo";
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.storage.kept.empty());
    REQUIRE(box.log.kept_back == std::vector<std::byte>(5, std::byte{0x17}));
}

TEST_CASE("a photo being kept is finished even when the session ends", "[photobox][storage]")
{
    ProbeBox box;
    box.log.keep_part = "photo";
    box.storage.holdNext();
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.storage.holding());
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    // The session waits for its photo, so it is still there.
    REQUIRE_FALSE(box.log.destroyed);
    box.storage.release();
    box.manual.executor.runReady();
    REQUIRE(box.log.kept_back == std::vector<std::byte>(5, std::byte{0x17}));
    REQUIRE(box.log.destroyed);
}

namespace
{
// Completes on its own executor, as EventStorage does on the storage thread.
class ElsewhereStorage final : public Pbox::PhotoStorage
{
  public:
    explicit ElsewhereStorage(Pbox::Testing::ManualExecutor &thread)
        : thread_{thread}
    {}

    Pbox::KeepSender keep(Pbox::EncodedImage image,
                          std::optional<Pbox::RawPhoto> /*raw*/,
                          Pbox::PhotoName /*name*/) override
    {
        return stdexec::schedule(Pbox::ExecutorScheduler{thread_}) |
               stdexec::then([image = std::move(image)]() mutable noexcept {
                   return Pbox::KeptPhoto{.image = std::move(image), .file = std::nullopt};
               }) |
               stdexec::upon_stopped([]() noexcept { return Pbox::KeptPhoto{}; });
    }

    void resend(std::string /*target_id*/) override
    {}

    Pbox::ShutdownSender shutdown() override
    {
        return stdexec::just();
    }

  private:
    Pbox::Testing::ManualExecutor &thread_;
};
} // namespace

TEST_CASE("a photo kept on another thread is handed back on the core", "[photobox][storage]")
{
    ProbeLog log;
    log.keep_part = "photo";
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::ManualExecutor storage_thread;
    Pbox::Testing::TestCamera camera;
    ElsewhereStorage storage{storage_thread};
    Pbox::Photobox photobox{
        manual.runtime(), {.camera = camera, .services = {.storage = &storage}}, probeConfig(log, {"a"})};
    manual.executor.runReady();
    photobox.startSession("a");
    manual.executor.runReady();
    storage_thread.runReady();
    // The storage is done, but the session only goes on when the core runs.
    REQUIRE_FALSE(log.kept_back.has_value());
    manual.executor.runReady();
    REQUIRE(log.kept_back == std::vector<std::byte>(5, std::byte{0x17}));
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("a presented photo offers its download", "[photobox][phone]")
{
    ProbeBox box;
    box.log.keep_parts = {"photo"};
    box.log.present_after_keeping = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.states.back().screen == GuestScreen::Presentation);
    REQUIRE(box.states.back().phone ==
            Pbox::PhoneOffer{.download_url = "http://box/d/page-1/", .wifi_join = std::string{kWifiJoin}});
    REQUIRE(box.share.files("page-1") == std::vector<std::string>{"photos/a_photo.jpg"});
}

TEST_CASE("a collage shares its shots and the collage on one page", "[photobox][phone]")
{
    ProbeBox box;
    box.log.keep_parts = {"shot-1", "shot-2", "collage"};
    box.log.present_after_keeping = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.share.pages().size() == 1);
    REQUIRE(box.share.files("page-1") ==
            std::vector<std::string>{"photos/a_shot-1.jpg", "photos/a_shot-2.jpg", "photos/a_collage.jpg"});
}

TEST_CASE("no download without a written photo", "[photobox][phone]")
{
    SECTION("the photo could not be written")
    {
        ProbeBox box;
        box.storage.failWrites();
        box.log.keep_parts = {"photo"};
        box.log.present_after_keeping = true;
        box.run([](auto &photobox) { photobox.startSession("a"); });
        REQUIRE(box.states.back().screen == GuestScreen::Presentation);
        REQUIRE_FALSE(box.states.back().phone.has_value());
        REQUIRE(box.share.pages().empty());
    }
    SECTION("there is no storage")
    {
        ProbeBox box{true, false};
        box.log.keep_parts = {"photo"};
        box.log.present_after_keeping = true;
        box.run([](auto &photobox) { photobox.startSession("a"); });
        REQUIRE(box.states.back().screen == GuestScreen::Presentation);
        REQUIRE_FALSE(box.states.back().phone.has_value());
        REQUIRE(box.share.pages().empty());
    }
    SECTION("phone download is off")
    {
        ProbeBox box{true, true, false};
        box.log.keep_parts = {"photo"};
        box.log.present_after_keeping = true;
        box.run([](auto &photobox) { photobox.startSession("a"); });
        REQUIRE(box.states.back().screen == GuestScreen::Presentation);
        REQUIRE_FALSE(box.states.back().phone.has_value());
    }
}

TEST_CASE("a session that kept some of its files shares those", "[photobox][phone]")
{
    ProbeBox box;
    // The first photo fails, so the page is only made by a later one.
    box.storage.failPart("shot-1");
    box.log.keep_parts = {"shot-1", "shot-2", "collage"};
    box.log.present_after_keeping = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.states.back().screen == GuestScreen::Presentation);
    REQUIRE(box.states.back().phone ==
            Pbox::PhoneOffer{.download_url = "http://box/d/page-1/", .wifi_join = std::string{kWifiJoin}});
    REQUIRE(box.share.files("page-1") == std::vector<std::string>{"photos/a_shot-2.jpg", "photos/a_collage.jpg"});
}

TEST_CASE("a photo kept after its session ended joins that session's page only", "[photobox][phone]")
{
    ProbeBox box;
    box.log.keep_parts = {"photo"};
    box.log.present_after_keeping = true;
    box.storage.holdNext();
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    // The next session keeps its photo at once and presents it on a page of its own.
    box.run([](auto &photobox) { photobox.startSession("b"); });
    const Pbox::PhoneOffer offer{.download_url = "http://box/d/page-1/", .wifi_join = std::string{kWifiJoin}};
    REQUIRE(box.states.back().phone == offer);
    const auto states_before = box.states.size();
    box.storage.release();
    box.manual.executor.runReady();
    REQUIRE(box.share.files("page-2") == std::vector<std::string>{"photos/a_photo.jpg"});
    REQUIRE(box.share.files("page-1") == std::vector<std::string>{"photos/b_photo.jpg"});
    // The late photo changes nothing guests see.
    REQUIRE(box.states.size() == states_before);
    REQUIRE(box.states.back().phone == offer);
}

TEST_CASE("the offer ends with the presentation", "[photobox][phone]")
{
    ProbeBox box;
    box.log.keep_parts = {"photo"};
    box.log.present_after_keeping = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.states.back().phone.has_value());
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    REQUIRE_FALSE(box.states.back().phone.has_value());
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.states.back().phone ==
            Pbox::PhoneOffer{.download_url = "http://box/d/page-2/", .wifi_join = std::string{kWifiJoin}});
}

TEST_CASE("another session's start hides the offer", "[photobox][phone]")
{
    ProbeBox box;
    box.log.presenting = true;
    box.log.keep_parts = {"photo"};
    box.log.present_after_keeping = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.states.back().phone.has_value());
    // The next session keeps nothing, so nothing of the first one may show.
    box.log.keep_parts.clear();
    box.run([](auto &photobox) { photobox.startSession("b"); });
    REQUIRE(box.states.back().active_session == "b");
    REQUIRE_FALSE(box.states.back().phone.has_value());
}

TEST_CASE("a buzzer starts its session", "[photobox][buzzer]")
{
    ProbeLog log;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    auto config = probeConfig(log, {"a", "b"});
    config.buzzers = {{"button-1", "a"}, {"button-2", "b"}};
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, std::move(config)};
    std::vector<Pbox::GuestState> states;
    photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
    manual.executor.runReady();

    photobox.pressBuzzer("nope");
    manual.executor.runReady();
    REQUIRE(states.back().screen == GuestScreen::Idle);
    REQUIRE(log.calls.empty());

    photobox.pressBuzzer("button-1");
    manual.executor.runReady();
    REQUIRE(states.back().active_session == "a");
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("a buzzer press is a trigger", "[photobox][buzzer]")
{
    ProbeLog log;
    log.presenting = true;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    auto config = probeConfig(log, {"a", "b"});
    config.buzzers = {{"button-2", "b"}};
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, std::move(config)};
    manual.executor.runReady();
    photobox.startSession("a");
    manual.executor.runReady();
    photobox.pressBuzzer("button-2");
    manual.executor.runReady();
    REQUIRE(log.calls == std::vector<std::string>{"a:start", "a:makeWay", "b:start"});
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("every observer hears every state", "[photobox]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Photobox photobox{manual.runtime(),
                            {.camera = camera},
                            Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
    std::vector<std::uint64_t> first;
    std::vector<std::uint64_t> second;
    photobox.addObserver([&](const Pbox::GuestState &state) { first.push_back(state.revision); });
    photobox.addObserver([&](const Pbox::GuestState &state) { second.push_back(state.revision); });
    manual.executor.runReady();
    photobox.startSession("single");
    manual.executor.runReady();
    manual.executor.advanceBy(std::chrono::seconds{1});
    REQUIRE(first.size() > 1);
    REQUIRE(first == second);
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

namespace
{
// Asks the box to let go of its devices, keeps what comes back and hands it the next ones.
struct Swap
{
    Swap(ProbeBox &box, Pbox::ServiceDevices next)
        : box{box}
    {
        scope.spawn(box.photobox.detachDevices() |
                    stdexec::then([this, next = std::move(next)](Pbox::ServiceDevices previous) mutable noexcept {
                        old = std::move(previous);
                        this->box.photobox.attachDevices(std::move(next));
                    }) |
                    stdexec::upon_error([](std::exception_ptr) noexcept {}) |
                    stdexec::upon_stopped([this]() noexcept { stopped = true; }));
    }
    Swap(const Swap &) = delete;
    Swap &operator=(const Swap &) = delete;
    Swap(Swap &&) = delete;
    Swap &operator=(Swap &&) = delete;
    // A failed check leaves the swap waiting, and only a shutdown ends it then.
    ~Swap()
    {
        if (not done())
        {
            box.shutDown();
        }
        stdexec::sync_wait(scope.on_empty());
    }

    bool done() const
    {
        return old.has_value() or stopped;
    }

    ProbeBox &box;
    std::optional<Pbox::ServiceDevices> old;
    bool stopped{false};
    exec::async_scope scope;
};

constexpr auto kQuietCheck = std::chrono::milliseconds{100};
} // namespace

TEST_CASE("devices swap at once while idle", "[photobox][swap]")
{
    Pbox::Testing::TestPrinter second;
    ProbeBox box;
    {
        Swap swap{box, {.printer = &second, .storage = &box.storage}};
        box.manual.executor.runReady();
        REQUIRE(swap.old.has_value());
        REQUIRE(swap.old->printer == &box.printer);
        REQUIRE(swap.old->share == &box.share);
    }
    box.log.print_copies = 1;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(second.pendingJobs() == 1);
    REQUIRE(box.printer.pendingJobs() == 0);
    second.completeJob();
    box.manual.executor.runReady();
}

TEST_CASE("a swap waits for the running session", "[photobox][swap]")
{
    Pbox::Testing::TestPrinter second;
    ProbeBox box;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    Swap swap{box, {.printer = &second}};
    box.manual.executor.runReady();
    REQUIRE_FALSE(swap.done());
    REQUIRE(box.states.back().paused);
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    box.manual.executor.advanceBy(kQuietCheck);
    REQUIRE(swap.old.has_value());
    REQUIRE_FALSE(box.states.back().paused);
}

TEST_CASE("a swap waits for counted copies to print", "[photobox][swap]")
{
    Pbox::Testing::TestPrinter second;
    ProbeBox box;
    box.log.print_copies = 1;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.printer.pendingJobs() == 1);
    Swap swap{box, {.printer = &second}};
    box.manual.executor.advanceBy(std::chrono::seconds{5});
    // The copies were counted, so the old printer must finish them first.
    REQUIRE_FALSE(swap.done());
    box.printer.completeJob();
    box.manual.executor.runReady();
    box.manual.executor.advanceBy(kQuietCheck);
    REQUIRE(swap.old.has_value());
}

TEST_CASE("no session starts while paused", "[photobox][swap]")
{
    Pbox::Testing::TestPrinter second;
    ProbeBox box;
    box.log.print_copies = 1;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    Swap swap{box, {.printer = &second}};
    box.manual.executor.runReady();
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    REQUIRE(box.states.back().paused);
    box.run([](auto &photobox) { photobox.startSession("b"); });
    box.run([](auto &photobox) { photobox.trigger("b"); });
    REQUIRE_FALSE(box.states.back().active_session.has_value());
    box.printer.completeJob();
    box.manual.executor.runReady();
    box.manual.executor.advanceBy(kQuietCheck);
    REQUIRE(swap.old.has_value());
    box.run([](auto &photobox) { photobox.startSession("b"); });
    REQUIRE(box.states.back().active_session == "b");
}

TEST_CASE("a held box starts nothing new, but a running session goes on", "[photobox]")
{
    ProbeBox box;
    box.log.print_copies = 1;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.holdStarts(true); });
    REQUIRE(box.states.back().held);
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    box.run([](auto &photobox) { photobox.startSession("b"); });
    box.run([](auto &photobox) { photobox.trigger("b"); });
    REQUIRE_FALSE(box.states.back().active_session.has_value());
    box.run([](auto &photobox) { photobox.holdStarts(false); });
    box.run([](auto &photobox) { photobox.startSession("b"); });
    REQUIRE(box.states.back().active_session == "b");
}

TEST_CASE("new buzzers light up right away", "[photobox][swap]")
{
    Pbox::Testing::TestBuzzer buzzer;
    ProbeBox box;
    {
        Swap swap{box, {.buzzers = {{.buzzer = buzzer, .session_id = "a"}}}};
        box.manual.executor.runReady();
        REQUIRE(swap.old.has_value());
    }
    REQUIRE(buzzer.shown == std::vector{Pbox::BuzzerLight::Idle});
}

TEST_CASE("shutdown during a pending swap stops it", "[photobox][swap]")
{
    Pbox::Testing::TestPrinter second;
    ProbeBox box;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    Swap swap{box, {.printer = &second}};
    box.manual.executor.runReady();
    REQUIRE_FALSE(swap.done());
    box.shutDown();
    REQUIRE(swap.stopped);
}

TEST_CASE("a start cannot hand over while paused", "[photobox][swap]")
{
    Pbox::Testing::TestPrinter second;
    ProbeBox box;
    box.log.presenting = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    Swap swap{box, {.printer = &second}};
    box.manual.executor.runReady();
    box.run([](auto &photobox) { photobox.startSession("b"); });
    // A presenting session would make way for b, but nothing new starts on the old devices.
    REQUIRE(box.states.back().active_session == "a");
    REQUIRE_FALSE(swap.done());
}

TEST_CASE("a photo still being written holds the swap", "[photobox][swap]")
{
    Pbox::Testing::TestPrinter second;
    ProbeBox box;
    box.log.keep_part = "photo";
    box.storage.holdNext();
    box.run([](auto &photobox) { photobox.startSession("a"); });
    box.run([](auto &photobox) { photobox.press(); });
    REQUIRE(box.states.back().screen == GuestScreen::Idle);
    Swap swap{box, {.printer = &second}};
    box.manual.executor.advanceBy(std::chrono::seconds{1});
    // The ended session still writes to the old storage, so it must not go yet.
    REQUIRE_FALSE(swap.done());
    box.storage.release();
    box.manual.executor.runReady();
    box.manual.executor.advanceBy(kQuietCheck);
    REQUIRE(swap.old.has_value());
}

TEST_CASE("the last shots are remembered", "[photobox]")
{
    Fixture f;
    std::vector<std::uint64_t> presented;
    for (int session = 0; session < 7; ++session)
    {
        presented.push_back(wholeSession(f));
    }
    REQUIRE(f.last().recent_preview_ids == std::vector<std::uint64_t>(presented.begin() + 2, presented.end()));
    REQUIRE(f.last().recent_preview_ids.size() == Pbox::kRecentShots);
}

TEST_CASE("a shot on the presentation screen counts once however often that screen changes", "[photobox]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    auto config = Pbox::PhotoboxConfig{.sessions = {{.id = "single", .name = "Einzelfoto"}}};
    config.session_types.emplace("single", Pbox::singleSession({.mode = Pbox::PrintMode::OnRequest}));
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera, .services = {.printer = &printer}}, std::move(config)};
    std::vector<Pbox::GuestState> states;
    photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
    photobox.startSession("single");
    manual.executor.runReady();
    manual.executor.advanceBy(3s);
    camera.completeCapture(cameraPhoto());
    manual.executor.runReady();
    photobox.press();
    manual.executor.runReady();
    REQUIRE(states.back().session.print->copies == 1);
    REQUIRE(states.back().recent_preview_ids.size() == 1);
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("a session that ended before its presentation leaves nothing", "[photobox]")
{
    Fixture f;
    f.start();
    f.advance(3s);
    f.camera.failCapture(std::make_exception_ptr(std::runtime_error{"lens cap"}));
    f.manual.executor.runReady();
    REQUIRE(f.last().screen == GuestScreen::Idle);
    REQUIRE(f.last().recent_preview_ids.empty());
}

TEST_CASE("another event starts with an empty table", "[photobox]")
{
    Fixture f;
    f.photobox.configure(eventConfig("hochzeit"));
    f.manual.executor.runReady();
    static_cast<void>(wholeSession(f));
    REQUIRE(f.last().recent_preview_ids.size() == 1);

    SECTION("at once while nothing runs")
    {
        f.photobox.configure(eventConfig("firmenfeier"));
        f.manual.executor.runReady();
        REQUIRE(f.last().recent_preview_ids.empty());
    }

    SECTION("after a running session, which still belongs to the old event")
    {
        f.start();
        f.photobox.configure(eventConfig("firmenfeier"));
        f.manual.executor.runReady();
        f.advance(3s);
        f.camera.completeCapture(cameraPhoto());
        f.manual.executor.runReady();
        REQUIRE(f.last().screen == GuestScreen::Presentation);
        REQUIRE(f.last().recent_preview_ids.size() == 2);
        f.advance(6s);
        REQUIRE(f.last().screen == GuestScreen::Idle);
        REQUIRE(f.last().recent_preview_ids.empty());
    }
}

TEST_CASE("the same event keeps its table across a reconfigure", "[photobox]")
{
    Fixture f;
    f.photobox.configure(eventConfig("hochzeit"));
    f.manual.executor.runReady();
    const auto shot = wholeSession(f);
    f.photobox.configure(eventConfig("hochzeit"));
    f.manual.executor.runReady();
    REQUIRE(f.last().recent_preview_ids == std::vector<std::uint64_t>{shot});
}

TEST_CASE("the look reaches guests", "[photobox]")
{
    Fixture f;
    auto config = Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}});
    config.look = {.event_name = "Anna & Ben", .paper_rgb = 0x112233};

    SECTION("at once while nothing runs")
    {
        f.photobox.configure(std::move(config));
        f.manual.executor.runReady();
        REQUIRE(f.last().look.event_name == "Anna & Ben");
        REQUIRE(f.last().look.paper_rgb == 0x112233);
    }

    SECTION("only after a running session, which keeps its look to the end")
    {
        f.start();
        const auto before = f.last().look;
        f.photobox.configure(std::move(config));
        f.manual.executor.runReady();
        REQUIRE(f.last().screen == GuestScreen::Countdown);
        REQUIRE(f.last().look == before);
        f.advance(3s);
        f.camera.completeCapture(cameraPhoto());
        f.manual.executor.runReady();
        f.advance(6s);
        REQUIRE(f.last().screen == GuestScreen::Idle);
        REQUIRE(f.last().look.event_name == "Anna & Ben");
    }
}

namespace
{
// A single session on a test storage whose free space the test sets.
struct SpaceBox
{
    /// The free space is set before the box is built, as on a disk that is already full.
    explicit SpaceBox(std::optional<std::uint64_t> free_bytes = std::nullopt)
        : photobox{manual.runtime(),
                   {.camera = camera, .services = {.storage = &withFreeBytes(storage, free_bytes)}},
                   Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})}
    {
        photobox.addObserver([this](const Pbox::GuestState &state) { states.push_back(state); });
        manual.executor.runReady();
    }
    SpaceBox(const SpaceBox &) = delete;
    SpaceBox &operator=(const SpaceBox &) = delete;
    SpaceBox(SpaceBox &&) = delete;
    SpaceBox &operator=(SpaceBox &&) = delete;
    ~SpaceBox()
    {
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
    }

    static Pbox::Testing::TestStorage &withFreeBytes(Pbox::Testing::TestStorage &storage,
                                                     std::optional<std::uint64_t> free_bytes)
    {
        storage.setFreeBytes(free_bytes);
        return storage;
    }

    const Pbox::GuestState &last() const
    {
        return states.back();
    }

    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestStorage storage;
    Pbox::Photobox photobox;
    std::vector<Pbox::GuestState> states;
};
} // namespace

TEST_CASE("a disk that is low at start warns at once", "[photobox][space]")
{
    const SpaceBox box{1'000'000'000};
    REQUIRE(box.last().space_warning.has_value());
    REQUIRE(box.last().space_warning == Pbox::SpaceWarning{.free_bytes = 1'000'000'000});
}

TEST_CASE("guests see a warning when space runs low", "[photobox][space]")
{
    SpaceBox box{3'000'000'000};
    REQUIRE_FALSE(box.last().space_warning);
    const auto published = box.states.size();
    box.storage.setFreeBytes(1'500'000'000);
    box.manual.executor.runReady();
    REQUIRE(box.last().space_warning == Pbox::SpaceWarning{.free_bytes = 1'500'000'000});
    // The value is rounded down to 100 MB, so a few bytes more change nothing guests see.
    box.storage.setFreeBytes(1'500'000'123);
    box.manual.executor.runReady();
    REQUIRE(box.states.size() == published + 1);
    box.storage.setFreeBytes(3'000'000'000);
    box.manual.executor.runReady();
    REQUIRE_FALSE(box.last().space_warning);
}

TEST_CASE("the warning appears during a session after a keep", "[photobox][space]")
{
    SpaceBox box{3'000'000'000};
    box.photobox.startSession("single");
    box.manual.executor.runReady();
    box.manual.executor.advanceBy(3s);
    box.storage.setFreeBytes(1'000'000'000);
    box.camera.completeCapture(cameraPhoto());
    box.manual.executor.runReady();
    REQUIRE(box.last().space_warning.has_value());
    REQUIRE(box.last().screen != GuestScreen::Idle);
}

TEST_CASE("failing saves warn guests", "[photobox][space]")
{
    SpaceBox box;
    box.storage.failWrites();
    box.manual.executor.runReady();
    // Nothing tells the box until a photo could not be saved.
    REQUIRE_FALSE(box.last().space_warning);
    box.photobox.startSession("single");
    box.manual.executor.runReady();
    box.manual.executor.advanceBy(3s);
    box.camera.completeCapture(cameraPhoto());
    box.manual.executor.runReady();
    REQUIRE(box.last().space_warning.has_value());
    REQUIRE(box.last().space_warning->saves_failing);
    REQUIRE_FALSE(box.last().space_warning->free_bytes.has_value());
}

TEST_CASE("the last warning stays while the devices change", "[photobox][space][swap]")
{
    // Declared first, because the box lets go of it while it shuts down.
    Pbox::Testing::TestStorage second;
    ProbeBox box;
    box.storage.setFreeBytes(1'000'000'000);
    box.manual.executor.runReady();
    exec::async_scope scope;
    std::optional<Pbox::ServiceDevices> old;
    scope.spawn(box.photobox.detachDevices() |
                stdexec::then([&old](Pbox::ServiceDevices previous) noexcept { old = std::move(previous); }) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    box.manual.executor.runReady();
    REQUIRE(old.has_value());
    // The old storage was let go of before it was handed back, so it reaches the box no more.
    REQUIRE_FALSE(box.storage.hasSpaceObserver());
    REQUIRE(box.states.back().paused);
    REQUIRE(box.states.back().space_warning == Pbox::SpaceWarning{.free_bytes = 1'000'000'000});

    box.run([&second](auto &photobox) { photobox.attachDevices({.storage = &second}); });
    REQUIRE(second.hasSpaceObserver());
    REQUIRE_FALSE(box.states.back().space_warning);
    second.setFreeBytes(1'200'000'000);
    box.manual.executor.runReady();
    REQUIRE(box.states.back().space_warning == Pbox::SpaceWarning{.free_bytes = 1'200'000'000});
    box.shutDown();
    // The storage outlives the box, so the box lets go of it before it is gone.
    REQUIRE_FALSE(second.hasSpaceObserver());
    stdexec::sync_wait(scope.on_empty());
}

TEST_CASE("a storage that changes after the box is gone reaches nothing", "[photobox][space]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestStorage storage;
    {
        Pbox::Photobox photobox{
            manual.runtime(),
            {.camera = camera, .services = {.storage = &storage}},
            Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
        manual.executor.runReady();
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
    }
    // A call into the gone box would show up under the address sanitizer.
    storage.setFreeBytes(1'000'000'000);
    manual.executor.runReady();
    REQUIRE_FALSE(storage.hasSpaceObserver());
}

namespace
{
Pbox::GuestWarning warning(const std::string &id, Pbox::WarningImportance importance)
{
    return {.id = id, .importance = importance, .text = PBOX_WARNING_TEXT("Test", id)};
}

Pbox::PhotoboxConfig warningConfig(ProbeLog &log, bool prints)
{
    auto config = probeConfig(log, {"a", "b"});
    config.prints = prints;
    return config;
}

// What the devices warn about before the box is built, and whether a session prints.
struct WarningStart
{
    std::vector<Pbox::GuestWarning> printer{};
    std::vector<Pbox::GuestWarning> storage{};
    bool prints{true};
};

// Two probe sessions, "a" and "b", on a printer and a storage that may warn before the box is built.
struct WarningBox
{
    explicit WarningBox(WarningStart start = {})
        : photobox{manual.runtime(),
                   {.camera = camera,
                    .services = {.printer = &warned(printer, std::move(start.printer)),
                                 .storage = &warned(storage, std::move(start.storage))}},
                   warningConfig(log, start.prints)}
    {
        photobox.addObserver([this](const Pbox::GuestState &state) { states.push_back(state); });
        manual.executor.runReady();
    }
    WarningBox(const WarningBox &) = delete;
    WarningBox &operator=(const WarningBox &) = delete;
    WarningBox(WarningBox &&) = delete;
    WarningBox &operator=(WarningBox &&) = delete;
    ~WarningBox()
    {
        shutDown();
    }

    template <class Device>
    static Device &warned(Device &device, std::vector<Pbox::GuestWarning> warnings)
    {
        device.setWarnings(std::move(warnings));
        return device;
    }

    void shutDown()
    {
        if (not std::exchange(shut_down, true))
        {
            Pbox::Testing::drive(manual.executor, photobox.shutdown());
        }
    }

    void run(auto command)
    {
        command(photobox);
        manual.executor.runReady();
    }

    bool sawIdleSince(std::size_t first_state) const
    {
        return std::ranges::any_of(states | std::views::drop(first_state),
                                   [](const Pbox::GuestState &state) { return state.screen == GuestScreen::Idle; });
    }

    // The ids guests see now, in the order they see them.
    std::vector<std::string> ids() const
    {
        std::vector<std::string> shown;
        for (const auto &warning : states.back().warnings)
        {
            shown.push_back(warning.id);
        }
        return shown;
    }

    ProbeLog log;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Testing::TestStorage storage;
    Pbox::Photobox photobox;
    std::vector<Pbox::GuestState> states;
    bool shut_down{false};
};

using Pbox::WarningImportance;
} // namespace

TEST_CASE("a device that warns at start shows at once", "[photobox][warnings]")
{
    const WarningBox box{{.printer = {warning("p.paper", WarningImportance::Problem)},
                          .storage = {warning("s.low", WarningImportance::Notice)}}};
    REQUIRE(box.ids() == std::vector<std::string>{"p.paper", "s.low"});
}

TEST_CASE("settings that hide a printer warning do not flash Idle during a handover", "[photobox][warnings]")
{
    WarningBox box{{.printer = {warning("p.paper", WarningImportance::Problem)}}};
    box.log.presenting = true;
    box.run([](auto &photobox) { photobox.startSession("a"); });
    REQUIRE(box.ids() == std::vector<std::string>{"p.paper"});
    box.run([&box](auto &photobox) { photobox.configure(warningConfig(box.log, false)); });
    const auto before = box.states.size();
    box.run([](auto &photobox) { photobox.trigger("b"); });
    REQUIRE(box.log.calls == std::vector<std::string>{"a:start", "a:makeWay", "b:start"});
    REQUIRE(box.states.back().active_session == "b");
    REQUIRE_FALSE(box.sawIdleSince(before));
    REQUIRE(box.ids().empty());
}

TEST_CASE("device warnings reach guests in order", "[photobox][warnings]")
{
    WarningBox box;
    box.storage.setWarnings({warning("s.low", WarningImportance::Notice)});
    box.printer.setWarnings({warning("p.paper", WarningImportance::Problem)});
    box.storage.setWarnings({warning("s.fail", WarningImportance::Critical)});
    box.manual.executor.runReady();
    REQUIRE(box.ids() == std::vector<std::string>{"s.fail", "p.paper"});
}

TEST_CASE("within one importance the first raised comes first", "[photobox][warnings]")
{
    WarningBox box;
    box.printer.setWarnings({warning("p.b", WarningImportance::Problem)});
    box.storage.setWarnings({warning("s.a", WarningImportance::Problem)});
    box.manual.executor.runReady();
    REQUIRE(box.ids() == std::vector<std::string>{"p.b", "s.a"});
}

TEST_CASE("an unchanged set publishes nothing", "[photobox][warnings]")
{
    WarningBox box;
    const auto published = box.states.size();
    box.printer.setWarnings({warning("p.paper", WarningImportance::Problem)});
    box.manual.executor.runReady();
    box.printer.setWarnings({warning("p.paper", WarningImportance::Problem)});
    box.manual.executor.runReady();
    REQUIRE(box.states.size() == published + 1);
}

TEST_CASE("printer warnings follow whether a session prints", "[photobox][warnings]")
{
    WarningBox box{{.printer = {warning("p.paper", WarningImportance::Problem)},
                    .storage = {warning("s.low", WarningImportance::Notice)},
                    .prints = false}};
    REQUIRE(box.ids() == std::vector<std::string>{"s.low"});
    box.run([&box](auto &photobox) { photobox.configure(warningConfig(box.log, true)); });
    REQUIRE(box.ids() == std::vector<std::string>{"p.paper", "s.low"});
    box.run([&box](auto &photobox) { photobox.configure(warningConfig(box.log, false)); });
    REQUIRE(box.ids() == std::vector<std::string>{"s.low"});
}

TEST_CASE("a source's last warnings stay while the devices change", "[photobox][warnings][swap]")
{
    // Declared first, because the box lets go of it while it shuts down.
    Pbox::Testing::TestStorage second;
    second.setWarnings({warning("s.new", WarningImportance::Notice)});
    WarningBox box{{.printer = {warning("p.paper", WarningImportance::Problem)},
                    .storage = {warning("s.low", WarningImportance::Notice)}}};
    exec::async_scope scope;
    std::optional<Pbox::ServiceDevices> old;
    scope.spawn(box.photobox.detachDevices() |
                stdexec::then([&old](Pbox::ServiceDevices previous) noexcept { old = std::move(previous); }) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    box.manual.executor.runReady();
    REQUIRE(old.has_value());
    // The old devices were let go of before they were handed back, so they reach the box no more.
    REQUIRE_FALSE(box.printer.hasWarningObserver());
    REQUIRE_FALSE(box.storage.hasWarningObserver());
    REQUIRE(box.states.back().paused);
    REQUIRE(box.ids() == std::vector<std::string>{"p.paper", "s.low"});

    // Without a printer its warning goes, and the new storage's first report replaces the old one's.
    box.run([&second](auto &photobox) { photobox.attachDevices({.storage = &second}); });
    REQUIRE(second.hasWarningObserver());
    REQUIRE(box.ids() == std::vector<std::string>{"s.new"});
    box.shutDown();
    // The storage outlives the box, so the box lets go of it before it is gone.
    REQUIRE_FALSE(second.hasWarningObserver());
    stdexec::sync_wait(scope.on_empty());
}

TEST_CASE("a source that reports after the box is gone reaches nothing", "[photobox][warnings]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Testing::TestStorage storage;
    {
        Pbox::Photobox photobox{
            manual.runtime(),
            {.camera = camera, .services = {.printer = &printer, .storage = &storage}},
            Pbox::Testing::withSingleSessions({.sessions = {{.id = "single", .name = "Einzelfoto"}}})};
        manual.executor.runReady();
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
    }
    // A call into the gone box would show up under the address sanitizer.
    printer.setWarnings({warning("p.paper", WarningImportance::Problem)});
    storage.setWarnings({warning("s.low", WarningImportance::Notice)});
    manual.executor.runReady();
    REQUIRE_FALSE(printer.hasWarningObserver());
    REQUIRE_FALSE(storage.hasWarningObserver());
}
