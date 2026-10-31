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
std::vector<std::pair<std::string, std::string>> problemsOf(const Pbox::EventSettings &event)
{
    std::vector<std::pair<std::string, std::string>> result;
    for (const auto &problem : Pbox::validate(event))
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
    event.capture_timeout = 0s;
    event.camera_recovery_timeout = -5s;
    REQUIRE(problemsOf(event) ==
            std::vector<std::pair<std::string, std::string>>{{"preview_duration", "must be at least 1 second"},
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
