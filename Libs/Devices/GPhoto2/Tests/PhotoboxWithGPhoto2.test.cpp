// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <optional>
#include <vector>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Testing/Sessions.hpp>
#include <catch2/catch_test_macros.hpp>
#include "CameraRig.hpp"

// The core and the gphoto2 camera together, so their health and failure
// contracts are checked end to end instead of only against test doubles.

using namespace std::chrono_literals;
using Pbox::GuestScreen;
using Pbox::Testing::broken;
using Pbox::Testing::FakeFactory;
using Pbox::Testing::focusFailed;
using Pbox::Testing::jpeg;
using Pbox::Testing::Next;

namespace
{
struct Box
{
    explicit Box(std::deque<Next> plan = {})
        : camera{Pbox::ExecutorScheduler{manual.executor},
                 manual.runtime(),
                 std::make_unique<FakeFactory>(script, std::move(plan))}
    {
        photobox.setObserver([this](const Pbox::GuestState &state) { screens.push_back(state.screen); });
        photobox.setPreviewObserver([this](Pbox::Preview) { ++previews; });
        manual.executor.runReady();
    }
    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;
    Box(Box &&) = delete;
    Box &operator=(Box &&) = delete;
    ~Box()
    {
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
        Pbox::Testing::drive(manual.executor, camera.shutdown());
    }

    bool sawScreen(GuestScreen screen) const
    {
        return std::ranges::contains(screens, screen);
    }

    std::shared_ptr<Pbox::Testing::FakeCameraScript> script{std::make_shared<Pbox::Testing::FakeCameraScript>()};
    Pbox::Testing::ManualRuntime manual;
    Pbox::GPhoto2Camera camera;
    Pbox::Photobox photobox{manual.runtime(),
                            camera,
                            nullptr,
                            Pbox::Testing::withSingleSessions(
                                {.sessions = {{.id = "single", .name = "Einzelfoto"}}, .preview_size = {320, 240}})};
    std::vector<GuestScreen> screens;
    int previews{0};
};
} // namespace

TEST_CASE("a failed autofocus ends the session instead of waiting for the camera", "[photobox][gphoto2camera]")
{
    Box box;
    box.script->captures.emplace_back(focusFailed());
    box.photobox.startSession("single");
    box.manual.executor.advanceBy(4s);
    REQUIRE(box.screens.back() == GuestScreen::Idle);
    REQUIRE_FALSE(box.sawScreen(GuestScreen::WaitingForCamera));
    REQUIRE(box.script->connects == 1);
}

TEST_CASE("a camera lost during the photo is waited for and the session goes on", "[photobox][gphoto2camera]")
{
    // The first reconnect finds no camera, the next one a second later does.
    Box box{{Next::Device, Next::NoCamera}};
    box.script->captures.emplace_back(broken());
    box.script->captures.emplace_back(jpeg({3000, 2000}));
    box.photobox.startSession("single");
    box.manual.executor.advanceBy(3100ms);
    REQUIRE(box.screens.back() == GuestScreen::WaitingForCamera);
    // After the reconnect the countdown starts over, then the photo is taken.
    box.manual.executor.advanceBy(5s);
    REQUIRE(box.previews == 1);
    REQUIRE(box.screens.back() == GuestScreen::Presentation);
    REQUIRE(box.script->connects == 3);
}
