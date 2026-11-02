// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Sessions/SingleSession.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <Pbox/Testing/TestPrinter.hpp>
#include <Pbox/Testing/TestShare.hpp>
#include <Pbox/Testing/TestStorage.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;
using Pbox::GuestScreen;
using Pbox::PrintMode;
using Pbox::PrintOffer;
using Pbox::PrintRules;

namespace
{
Pbox::PhotoboxConfig twoSessions(PrintRules rules)
{
    Pbox::PhotoboxConfig config{
        .sessions = {{.id = "single", .name = "Einzelfoto"}, {.id = "other", .name = "Noch eins"}}};
    config.session_types.emplace("single", Pbox::singleSession(rules));
    config.session_types.emplace("other", Pbox::singleSession(rules));
    return config;
}

// A single session that has reached its presentation, with preview_duration 6 s.
struct Presenting
{
    explicit Presenting(PrintRules rules = {}, bool with_printer = true)
        : photobox{manual.runtime(),
                   {.camera = camera, .services = {.printer = with_printer ? &printer : nullptr, .storage = &storage}},
                   twoSessions(rules)}
    {
        photobox.addObserver([this](const Pbox::GuestState &state) { states.push_back(state); });
        photobox.startSession("single");
        manual.executor.runReady();
        manual.executor.advanceBy(3s);
        auto photo = Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view());
        photo_bytes.assign(photo.bytes().begin(), photo.bytes().end());
        camera.completeCapture(std::move(photo));
        manual.executor.runReady();
        REQUIRE(last().screen == GuestScreen::Presentation);
    }
    Presenting(const Presenting &) = delete;
    Presenting &operator=(const Presenting &) = delete;
    Presenting(Presenting &&) = delete;
    Presenting &operator=(Presenting &&) = delete;
    ~Presenting()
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

    const Pbox::GuestState &last() const
    {
        return states.back();
    }

    void press()
    {
        photobox.press();
        manual.executor.runReady();
    }

    void trigger(std::string id)
    {
        photobox.trigger(std::move(id));
        manual.executor.runReady();
    }

    void advance(std::chrono::milliseconds duration)
    {
        manual.executor.advanceBy(duration);
    }

    std::vector<std::byte> photo_bytes;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Testing::TestStorage storage;
    Pbox::Photobox photobox;
    std::vector<Pbox::GuestState> states;
    bool shut_down{false};
};
} // namespace

TEST_CASE("presses add copies and the idle time prints them", "[presenter]")
{
    Presenting box;
    REQUIRE(box.last().session.print == PrintOffer{0, 3, false, 4000ms});
    box.press();
    box.press();
    REQUIRE(box.last().session.print == PrintOffer{2, 3, false, 4000ms});
    REQUIRE(box.printer.pendingJobs() == 0);
    box.advance(4s);
    REQUIRE(box.printer.pendingJobs() == 1);
    REQUIRE(box.printer.oldestJob().copies == 2);
    const auto bytes = box.printer.oldestJob().image.bytes();
    REQUIRE(std::vector<std::byte>(bytes.begin(), bytes.end()) == box.photo_bytes);
    REQUIRE(box.last().session.print->sent);
}

TEST_CASE("copies stop at the maximum and print at once", "[presenter]")
{
    Presenting box;
    box.press();
    box.press();
    box.press();
    REQUIRE(box.printer.pendingJobs() == 1);
    REQUIRE(box.printer.oldestJob().copies == 3);
    REQUIRE(box.last().session.print == PrintOffer{3, 3, true, 4000ms});
    box.press();
    REQUIRE(box.printer.receivedJobs() == 1);
    REQUIRE(box.last().session.print->copies == 3);
    // A guest who keeps pressing their buzzer does not start a new session by accident.
    box.trigger("single");
    REQUIRE(box.last().screen == GuestScreen::Presentation);
    box.advance(6s);
    REQUIRE(box.last().screen == GuestScreen::Idle);
}

TEST_CASE("always prints one copy unless more are added", "[presenter]")
{
    Presenting box{{.mode = PrintMode::Always}};
    REQUIRE(box.last().session.print == PrintOffer{1, 3, false, 4000ms});
    box.advance(4s);
    REQUIRE(box.printer.pendingJobs() == 1);
    REQUIRE(box.printer.oldestJob().copies == 1);
}

TEST_CASE("always with a single copy prints at once", "[presenter]")
{
    Presenting box{{.mode = PrintMode::Always, .max_copies = 1}};
    REQUIRE(box.last().session.print == PrintOffer{1, 1, true, 4000ms});
    REQUIRE(box.printer.pendingJobs() == 1);
    box.press();
    REQUIRE(box.printer.receivedJobs() == 1);
}

TEST_CASE("nothing is offered when printing is off or no printer is set", "[presenter]")
{
    for (const bool with_printer : {true, false})
    {
        Presenting box{{.mode = with_printer ? PrintMode::Off : PrintMode::OnRequest}, with_printer};
        REQUIRE_FALSE(box.last().session.print.has_value());
        box.press();
        box.advance(4s);
        REQUIRE(box.printer.receivedJobs() == 0);
        box.trigger("single");
        REQUIRE(box.last().screen == GuestScreen::Countdown);
    }
}

TEST_CASE("each copy keeps the result on screen longer", "[presenter]")
{
    Presenting box;
    box.advance(5s);
    box.press();
    box.advance(5s);
    REQUIRE(box.last().screen == GuestScreen::Presentation);
    REQUIRE(box.printer.pendingJobs() == 1);
    box.advance(1s);
    REQUIRE(box.last().screen == GuestScreen::Idle);
}

TEST_CASE("counted copies print when the next session starts", "[presenter]")
{
    Presenting box;
    box.press();
    box.press();
    const auto before = box.states.size();
    box.trigger("other");
    REQUIRE(std::ranges::none_of(box.states | std::views::drop(before),
                                 [](const Pbox::GuestState &state) { return state.screen == GuestScreen::Idle; }));
    REQUIRE(box.printer.pendingJobs() == 1);
    REQUIRE(box.printer.oldestJob().copies == 2);
    REQUIRE(box.last().screen == GuestScreen::Countdown);
    REQUIRE(box.last().active_session == "other");
}

TEST_CASE("counted copies print when the presentation ends first", "[presenter]")
{
    Presenting box{{.confirm_delay = 10s}};
    box.press();
    box.advance(6s);
    REQUIRE(box.printer.pendingJobs() == 1);
    REQUIRE(box.printer.oldestJob().copies == 1);
    REQUIRE(box.last().screen == GuestScreen::Idle);
}

TEST_CASE("counted copies are dropped at shutdown", "[presenter]")
{
    Presenting box;
    box.press();
    box.shutDown();
    REQUIRE(box.printer.receivedJobs() == 0);
}

TEST_CASE("buzzers are ignored while a photo is being taken", "[presenter]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestPrinter printer;
    Pbox::Photobox photobox{manual.runtime(), {.camera = camera, .services = {.printer = &printer}}, twoSessions({})};
    std::vector<Pbox::GuestState> states;
    photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
    photobox.startSession("single");
    manual.executor.runReady();
    photobox.trigger("single");
    photobox.trigger("other");
    manual.executor.runReady();
    REQUIRE(states.back().screen == GuestScreen::Countdown);
    REQUIRE(states.back().active_session == "single");
    manual.executor.advanceBy(3s);
    photobox.trigger("single");
    photobox.trigger("other");
    manual.executor.runReady();
    REQUIRE(states.back().screen == GuestScreen::Capturing);
    REQUIRE(states.back().active_session == "single");
    REQUIRE(camera.pendingCaptures() == 1);
    camera.abandonCapture();
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}

TEST_CASE("a single photo is kept before it is shown", "[presenter][storage]")
{
    Presenting box;
    REQUIRE(box.storage.kept.size() == 1);
    REQUIRE(box.storage.kept.front().session_id == "single");
    REQUIRE(box.storage.kept.front().part == "photo");
    REQUIRE(box.storage.bytes.front() == box.photo_bytes);
    box.press();
    box.advance(4s);
    const auto printed = box.printer.oldestJob().image.bytes();
    REQUIRE(std::vector<std::byte>(printed.begin(), printed.end()) == box.photo_bytes);
}

TEST_CASE("the screen knows when the next round starts", "[presenter]")
{
    SECTION("after the time guests have to look at the result")
    {
        Presenting box;
        REQUIRE(box.last().session.next_round_in == 6s);
        const auto revision = box.last().session.next_round_revision;
        REQUIRE(revision > 0);

        // The same time again, so only the revision tells the screen to start over.
        box.press();
        REQUIRE(box.last().session.print->copies == 1);
        REQUIRE(box.last().session.next_round_in == 6s);
        REQUIRE(box.last().session.next_round_revision == revision + 1);
    }

    SECTION("only when the copies print, which restarts nothing")
    {
        Presenting box;
        box.press();
        const auto revision = box.last().session.next_round_revision;
        box.advance(4s);
        REQUIRE(box.last().session.print->sent);
        REQUIRE(box.last().session.next_round_revision == revision);
    }

    SECTION("after the longer download time when guests can scan a code")
    {
        Pbox::Testing::ManualRuntime manual;
        Pbox::Testing::TestCamera camera;
        Pbox::Testing::TestStorage storage;
        Pbox::Testing::TestShare share;
        Pbox::Photobox photobox{manual.runtime(),
                                {.camera = camera, .services = {.storage = &storage, .share = &share}},
                                twoSessions({.mode = PrintMode::Off})};
        std::vector<Pbox::GuestState> states;
        photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
        photobox.startSession("single");
        manual.executor.runReady();
        manual.executor.advanceBy(3s);
        camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
        manual.executor.runReady();
        REQUIRE(states.back().screen == GuestScreen::Presentation);
        REQUIRE(states.back().session.next_round_in == 45s);
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
    }

    SECTION("nothing is announced before the presentation")
    {
        Pbox::Testing::ManualRuntime manual;
        Pbox::Testing::TestCamera camera;
        Pbox::Photobox photobox{manual.runtime(), {.camera = camera}, twoSessions({.mode = PrintMode::Off})};
        std::vector<Pbox::GuestState> states;
        photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
        photobox.startSession("single");
        manual.executor.runReady();
        REQUIRE(states.back().screen == GuestScreen::Countdown);
        REQUIRE(states.back().session.next_round_in == 0s);
        REQUIRE(states.back().session.next_round_revision == 0);
        Pbox::Testing::drive(manual.executor, photobox.shutdown());
    }
}

TEST_CASE("a download keeps the result up long enough to scan", "[presenter][phone]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::TestCamera camera;
    Pbox::Testing::TestStorage storage;
    Pbox::Testing::TestShare share;
    Pbox::Photobox photobox{manual.runtime(),
                            {.camera = camera, .services = {.storage = &storage, .share = &share}},
                            twoSessions({.mode = PrintMode::Off})};
    std::vector<Pbox::GuestState> states;
    photobox.addObserver([&](const Pbox::GuestState &state) { states.push_back(state); });
    photobox.startSession("single");
    manual.executor.runReady();
    manual.executor.advanceBy(3s);
    camera.completeCapture(Pbox::encodeJpeg(Pbox::makeTestPattern({600, 400}, 1).view()));
    manual.executor.runReady();
    REQUIRE(states.back().phone.has_value());
    // Past the plain preview time the codes still show.
    manual.executor.advanceBy(10s);
    REQUIRE(states.back().screen == GuestScreen::Presentation);
    manual.executor.advanceBy(35s);
    REQUIRE(states.back().screen == GuestScreen::Idle);
    Pbox::Testing::drive(manual.executor, photobox.shutdown());
}
