// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Settings/SettingsStore.hpp"
#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>
#include "AtomicFile.hpp"
#include "EventId.hpp"
#include "Pbox/Settings/Json.hpp"
#include "Pbox/Settings/Validation.hpp"

namespace Pbox
{
namespace
{
namespace fs = std::filesystem;

const fs::path kBoxFile{"box.json"};
const fs::path kEventsFolder{"events"};
const fs::path kEventFile{"event.json"};

fs::path relativeEventFile(std::string_view id)
{
    return kEventsFolder / id / kEventFile;
}

SettingsProblem problemIn(fs::path file, std::string message)
{
    return {.file = std::move(file), .line = std::nullopt, .field = {}, .message = std::move(message)};
}

// A failing USB stick or a folder where a file belongs must become a problem
// like any other, so no read error may escape as an exception.
std::expected<std::string, std::string> readText(const fs::path &file)
{
    std::error_code error;
    if (not fs::is_regular_file(file, error))
    {
        return std::unexpected(error ? error.message() : std::string{"is not a file"});
    }
    try
    {
        std::ifstream stream{file, std::ios::binary};
        if (not stream)
        {
            return std::unexpected(std::string{"could not be opened"});
        }
        std::string text{std::istreambuf_iterator<char>{stream}, {}};
        if (stream.bad())
        {
            return std::unexpected(std::string{"could not be read"});
        }
        return text;
    }
    catch (const std::ios_base::failure &failure)
    {
        return std::unexpected(std::format("could not be read: {}", failure.code().message()));
    }
}

void forgetProblemsOf(std::vector<SettingsProblem> &problems, const fs::path &file)
{
    std::erase_if(problems, [&](const SettingsProblem &problem) { return problem.file == file; });
}
} // namespace

SettingsStore::SettingsStore(std::filesystem::path root)
    : root_{std::move(root)}
{
    fs::create_directories(root_ / kEventsFolder);
    open();
}

const BoxSettings &SettingsStore::box() const noexcept
{
    return box_;
}

const EventSettings &SettingsStore::event() const noexcept
{
    return event_;
}

const std::string &SettingsStore::currentEventId() const noexcept
{
    return box_.current_event;
}

std::filesystem::path SettingsStore::eventFolder() const
{
    return root_ / kEventsFolder / box_.current_event;
}

std::span<const SettingsProblem> SettingsStore::problems() const noexcept
{
    return problems_;
}

fs::path SettingsStore::boxFile() const
{
    return root_ / kBoxFile;
}

fs::path SettingsStore::eventFile(std::string_view id) const
{
    return root_ / relativeEventFile(id);
}

bool SettingsStore::eventExists(std::string_view id) const
{
    std::error_code ignored;
    return isEventId(id) and fs::is_regular_file(eventFile(id), ignored);
}

std::expected<EventSettings, std::vector<SettingsProblem>> SettingsStore::loadEvent(std::string_view id) const
{
    const auto file = relativeEventFile(id);
    if (not eventExists(id))
    {
        return std::unexpected(std::vector{problemIn(file, std::format("the event '{}' does not exist", id))});
    }
    const auto text = readText(root_ / file);
    if (not text)
    {
        return std::unexpected(std::vector{problemIn(file, text.error())});
    }
    auto event = parseEventSettings(*text);
    if (not event)
    {
        auto problem = std::move(event.error());
        problem.file = file;
        return std::unexpected(std::vector{std::move(problem)});
    }
    auto problems = validate(*event);
    if (not problems.empty())
    {
        for (auto &problem : problems)
        {
            problem.file = file;
        }
        return std::unexpected(std::move(problems));
    }
    return std::move(*event);
}

void SettingsStore::open()
{
    // Only files that are missing or loaded fine may be written while opening.
    bool box_writable{true};
    std::error_code ignored;
    if (fs::exists(boxFile(), ignored))
    {
        const auto text = readText(boxFile());
        auto box = text ? parseBoxSettings(*text) : std::unexpected(problemIn({}, text.error()));
        if (box)
        {
            box_ = std::move(*box);
        }
        else
        {
            auto problem = std::move(box.error());
            problem.file = kBoxFile;
            problems_.push_back(std::move(problem));
            box_writable = false;
        }
    }

    const auto wanted = box_.current_event;
    if (eventExists(wanted))
    {
        // A broken current event stays current, so fixing its file by hand brings it back.
        auto event = loadEvent(wanted);
        if (event)
        {
            event_ = std::move(*event);
        }
        else
        {
            std::ranges::move(event.error(), std::back_inserter(problems_));
        }
        return;
    }
    const bool box_missing = box_writable and not fs::exists(boxFile(), ignored);
    if (not wanted.empty())
    {
        problems_.push_back({.file = kBoxFile,
                             .line = std::nullopt,
                             .field = "current_event",
                             .message = std::format("the event '{}' does not exist", wanted)});
    }
    else if (box_writable and not box_missing)
    {
        // Only a hand edit leaves box.json without an event, so it is worth pointing out.
        problems_.push_back(
            {.file = kBoxFile, .line = std::nullopt, .field = "current_event", .message = "no event is chosen"});
    }

    for (const auto &summary : events())
    {
        if (auto event = loadEvent(summary.id))
        {
            box_.current_event = summary.id;
            event_ = std::move(*event);
            // A missing box.json is created, so the next start opens the same event.
            if (box_missing)
            {
                writeBox(box_);
            }
            return;
        }
    }

    // There is no usable event at all, so the box starts a first one.
    const EventSettings first;
    box_.current_event = eventIdFor(first.name, first.date, [this](std::string_view id) {
        std::error_code error;
        return fs::exists(root_ / kEventsFolder / id, error);
    });
    event_ = first;
    if (box_writable)
    {
        fs::create_directories(eventFile(box_.current_event).parent_path());
        writeFileAtomically(eventFile(box_.current_event), toJson(event_));
        syncFolder(root_ / kEventsFolder);
        writeBox(box_);
    }
}

void SettingsStore::writeBox(const BoxSettings &box) const
{
    writeFileAtomically(boxFile(), toJson(box));
}

void SettingsStore::saveBox(BoxSettings box)
{
    box.current_event = box_.current_event;
    writeBox(box);
    box_ = std::move(box);
    forgetProblemsOf(problems_, kBoxFile);
}

std::expected<void, std::vector<SettingsProblem>> SettingsStore::saveEvent(EventSettings event)
{
    const auto file = relativeEventFile(box_.current_event);
    auto problems = validate(event);
    if (not problems.empty())
    {
        for (auto &problem : problems)
        {
            problem.file = file;
        }
        return std::unexpected(std::move(problems));
    }
    try
    {
        fs::create_directories(eventFolder());
        writeFileAtomically(root_ / file, toJson(event));
    }
    catch (const fs::filesystem_error &error)
    {
        return std::unexpected(std::vector{problemIn(file, error.code().message())});
    }
    event_ = std::move(event);
    forgetProblemsOf(problems_, file);
    return {};
}

std::vector<EventSummary> SettingsStore::events() const
{
    std::vector<EventSummary> result;
    std::error_code error;
    for (const auto &entry : fs::directory_iterator{root_ / kEventsFolder, error})
    {
        const auto id = entry.path().filename().string();
        if (not entry.is_directory(error) or not isEventId(id))
        {
            continue;
        }
        // Only the name and date matter here, so an event that fails validation still shows up.
        const auto text = readText(entry.path() / kEventFile);
        const auto event = text ? parseEventSettings(*text) : std::unexpected(problemIn({}, text.error()));
        if (event)
        {
            result.push_back({.id = id, .name = event->name, .date = event->date, .readable = true});
        }
        else
        {
            result.push_back({.id = id, .name = id, .date = std::nullopt, .readable = false});
        }
    }
    std::ranges::sort(result, [](const EventSummary &a, const EventSummary &b) {
        if (a.date != b.date)
        {
            // Dated events first, newest at the top.
            if (not a.date or not b.date)
            {
                return a.date.has_value();
            }
            return *a.date > *b.date;
        }
        return a.id < b.id;
    });
    return result;
}

std::string SettingsStore::createEvent(std::string name, std::optional<std::chrono::year_month_day> date)
{
    const auto id = eventIdFor(name, date, [this](std::string_view candidate) {
        std::error_code error;
        return fs::exists(root_ / kEventsFolder / candidate, error);
    });
    auto event = event_;
    event.name = std::move(name);
    event.date = date;
    event.camera.clear();

    auto box = box_;
    box.current_event = id;
    const auto folder = eventFile(id).parent_path();
    try
    {
        fs::create_directories(folder);
        writeFileAtomically(eventFile(id), toJson(event));
        syncFolder(root_ / kEventsFolder);
        writeBox(box);
    }
    catch (...)
    {
        // A half-created event would show up in the list without ever having been chosen.
        std::error_code ignored;
        fs::remove_all(folder, ignored);
        throw;
    }
    box_ = std::move(box);
    event_ = std::move(event);
    problems_.clear();
    return id;
}

std::expected<void, std::vector<SettingsProblem>> SettingsStore::switchEvent(std::string_view id)
{
    auto event = loadEvent(id);
    if (not event)
    {
        return std::unexpected(std::move(event.error()));
    }
    auto box = box_;
    box.current_event = std::string{id};
    try
    {
        writeBox(box);
    }
    catch (const fs::filesystem_error &error)
    {
        return std::unexpected(std::vector{problemIn(kBoxFile, error.code().message())});
    }
    box_ = std::move(box);
    event_ = std::move(*event);
    problems_.clear();
    return {};
}
} // namespace Pbox
