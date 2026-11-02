// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Settings/SettingsStore.hpp"
#include <algorithm>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>
#include <Pbox/Files/AtomicFile.hpp>
#include "EventId.hpp"
#include "Pbox/Settings/Json.hpp"
#include "Pbox/Settings/Validation.hpp"

namespace Pbox
{
namespace
{
namespace fs = std::filesystem;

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

enum class Presence : std::uint8_t
{
    Missing,
    Present,
    Unknown,
};

// Only a confirmed "not there" counts as missing. A stick that fails to answer
// must never look empty, or the box would write over files it could not read.
Presence presenceOf(const fs::path &path, std::error_code &error)
{
    const auto status = fs::symlink_status(path, error);
    if (status.type() == fs::file_type::not_found)
    {
        error.clear();
        return Presence::Missing;
    }
    return error ? Presence::Unknown : Presence::Present;
}

// Used when picking a new folder name. A folder that cannot be checked is
// never treated as free, so an existing event is never replaced.
bool isTaken(const fs::path &path)
{
    std::error_code error;
    switch (presenceOf(path, error))
    {
    case Presence::Missing:
        return false;
    case Presence::Present:
        return true;
    case Presence::Unknown:
        break;
    }
    throw fs::filesystem_error{"Could not check the settings folder", path, error};
}

// Creates a folder that did not exist before, so a failure later may remove it again.
void createNewFolder(const fs::path &folder)
{
    if (not fs::create_directory(folder))
    {
        throw fs::filesystem_error{
            "The event folder exists already", folder, std::make_error_code(std::errc::file_exists)};
    }
}

void forgetProblemsOf(std::vector<SettingsProblem> &problems, const fs::path &file)
{
    std::erase_if(problems, [&](const SettingsProblem &problem) { return problem.file == file; });
}

// The sessions and the look name these by a relative path, so a new event needs its own copies to stay self-contained.
void copyEventFiles(const fs::path &from, const fs::path &to)
{
    for (const auto *folder : {"templates", "fonts"})
    {
        if (fs::exists(from / folder))
        {
            // Made first, because a copy takes over the source's rights, and a failure must be able to clean up.
            fs::create_directories(to / folder);
            fs::copy(from / folder, to / folder, fs::copy_options::recursive);
            // event.json names these right after, so they must not come back empty after a power cut.
            for (const auto &entry : fs::recursive_directory_iterator{to / folder})
            {
                if (entry.is_directory())
                {
                    syncFolder(entry.path());
                }
                else
                {
                    syncFile(entry.path());
                }
            }
            syncFolder(to / folder);
        }
    }
    syncFolder(to);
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
    return eventFolder(box_.current_event);
}

std::filesystem::path SettingsStore::eventFolder(const std::string &id) const
{
    return root_ / kEventsFolder / id;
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
    return isEventId(id) and presenceOf(eventFile(id), ignored) != Presence::Missing;
}

std::expected<EventSettings, std::vector<SettingsProblem>> SettingsStore::loadEvent(std::string_view id) const
{
    const auto file = relativeEventFile(id);
    // Anything that is there but cannot be read is reported by readText below.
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
    std::error_code error;
    const auto box_presence = presenceOf(boxFile(), error);
    if (box_presence == Presence::Unknown)
    {
        problems_.push_back(problemIn(kBoxFile, std::format("could not be checked: {}", error.message())));
        box_writable = false;
        box_broken_ = true;
        // Nothing of the file was read, so its PIN is unknown and the menu stays shut.
        box_pin_unknown_ = true;
    }
    else if (box_presence == Presence::Present)
    {
        // A box.json from before it held passwords is made private now, broken or not, because that changes no
        // content. A stick that cannot do that is no problem.
        std::error_code ignored;
        fs::permissions(boxFile(), kPrivateFile, ignored);
        const auto text = readText(boxFile());
        auto box = text ? parseBoxSettings(*text) : std::unexpected(problemIn({}, text.error()));
        auto box_problems = box ? validate(*box) : std::vector{std::move(box.error())};
        if (box_problems.empty())
        {
            box_ = std::move(*box);
        }
        else
        {
            // The box runs on defaults, which have no PIN. The PIN the file holds still guards the menu, and it
            // goes into the defaults, so replacing the file keeps it. It is read on its own when the rest of the
            // file is refused. A PIN that is unknown or that the pad cannot type leaves the menu shut until the
            // file is fixed by hand.
            std::optional<std::string> pin;
            if (box)
            {
                pin = box->admin_pin;
            }
            else if (text)
            {
                pin = adminPinOf(*text);
            }
            if (pin.has_value() and isValidAdminPin(*pin))
            {
                box_.admin_pin = *pin;
            }
            else
            {
                box_pin_unknown_ = true;
            }
            // A box file with mistakes runs on defaults, like an event file with mistakes.
            for (auto &problem : box_problems)
            {
                problem.file = kBoxFile;
                problems_.push_back(std::move(problem));
            }
            box_writable = false;
            box_broken_ = true;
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
            event_broken_ = true;
        }
        return;
    }
    const bool box_missing = box_presence == Presence::Missing;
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
    // When nothing is written, a folder that cannot be checked simply counts as
    // taken, so a failing stick never stops the box from running on defaults.
    box_.current_event = eventIdFor(first.name, first.date, [this, box_writable](std::string_view id) {
        const auto folder = root_ / kEventsFolder / id;
        if (box_writable)
        {
            return isTaken(folder);
        }
        std::error_code ignored;
        return presenceOf(folder, ignored) != Presence::Missing;
    });
    event_ = first;
    if (box_writable)
    {
        createNewFolder(eventFile(box_.current_event).parent_path());
        writeFileAtomically(eventFile(box_.current_event), toJson(event_));
        syncFolder(root_ / kEventsFolder);
        writeBox(box_);
    }
}

void SettingsStore::writeBox(const BoxSettings &box) const
{
    // It holds passwords, so only the user running the box may read it.
    writeFileAtomically(boxFile(), toJson(box), kPrivateFile);
}

bool SettingsStore::boxBroken() const noexcept
{
    return box_broken_;
}

bool SettingsStore::eventBroken() const noexcept
{
    return event_broken_;
}

std::optional<std::string> SettingsStore::menuPin() const
{
    if (box_broken_ and box_pin_unknown_)
    {
        return std::nullopt;
    }
    return box_.admin_pin;
}

std::optional<SettingsProblem> SettingsStore::keepsBrokenBox(BrokenFile broken) const
{
    if (box_broken_ and broken == BrokenFile::Keep)
    {
        return problemIn(kBoxFile, "has mistakes or could not be read, and is kept until it is replaced on purpose");
    }
    return std::nullopt;
}

std::expected<void, std::vector<SettingsProblem>> SettingsStore::saveBox(BoxSettings box, BrokenFile broken)
{
    if (auto kept = keepsBrokenBox(broken))
    {
        return std::unexpected(std::vector{std::move(*kept)});
    }
    box.current_event = box_.current_event;
    auto problems = validate(box);
    if (not problems.empty())
    {
        for (auto &problem : problems)
        {
            problem.file = kBoxFile;
        }
        return std::unexpected(std::move(problems));
    }
    // The message names the file that failed, so the admin can point at it. The problem is always box.json's,
    // because that is what tells a caller that the box was not saved.
    auto failed = kBoxFile;
    try
    {
        // A broken box.json ran on an event that may only exist in memory. It gets its file before box.json names it.
        if (not eventExists(box.current_event))
        {
            failed = relativeEventFile(box.current_event);
            const auto folder = eventFile(box.current_event).parent_path();
            createNewFolder(folder);
            try
            {
                writeFileAtomically(eventFile(box.current_event), toJson(event_));
            }
            catch (...)
            {
                // Only the folder this call created goes, so a retry can create it again.
                std::error_code ignored;
                fs::remove_all(folder, ignored);
                throw;
            }
            syncFolder(root_ / kEventsFolder);
            failed = kBoxFile;
        }
        writeBox(box);
    }
    catch (const fs::filesystem_error &error)
    {
        const auto reason = error.code().message();
        return std::unexpected(std::vector{
            problemIn(kBoxFile, failed == kBoxFile ? reason : std::format("{}: {}", failed.generic_string(), reason))});
    }
    box_ = std::move(box);
    box_broken_ = false;
    forgetProblemsOf(problems_, kBoxFile);
    return {};
}

std::expected<void, std::vector<SettingsProblem>> SettingsStore::saveEvent(EventSettings event, BrokenFile broken)
{
    const auto file = relativeEventFile(box_.current_event);
    // The defaults shown for a broken event would otherwise replace the hand-made one for good.
    if (event_broken_ and broken == BrokenFile::Keep)
    {
        return std::unexpected(std::vector{
            problemIn(file, "has mistakes or could not be read, and is kept until it is replaced on purpose")});
    }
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
        if (fs::create_directories(eventFolder()))
        {
            syncFolder(root_ / kEventsFolder);
        }
        writeFileAtomically(root_ / file, toJson(event));
    }
    catch (const fs::filesystem_error &error)
    {
        return std::unexpected(std::vector{problemIn(file, error.code().message())});
    }
    event_ = std::move(event);
    event_broken_ = false;
    forgetProblemsOf(problems_, file);
    return {};
}

std::vector<EventSummary> SettingsStore::events() const
{
    std::vector<EventSummary> result;
    std::error_code error;
    // Advanced with error codes, because a failing stick must not turn listing into a crash.
    fs::directory_iterator it{root_ / kEventsFolder, error};
    for (; not error and it != fs::directory_iterator{}; it.increment(error))
    {
        const auto &entry = *it;
        const auto id = entry.path().filename().string();
        std::error_code entry_error;
        if (not entry.is_directory(entry_error) or not isEventId(id))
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

std::expected<std::string, std::vector<SettingsProblem>> SettingsStore::createEvent(
    std::string name, std::optional<std::chrono::year_month_day> date, BrokenFile broken)
{
    if (auto kept = keepsBrokenBox(broken))
    {
        return std::unexpected(std::vector{std::move(*kept)});
    }
    auto event = event_;
    event.name = name;
    event.date = date;
    event.camera.clear();
    // Checked before anything is written, so the file always loads again.
    if (auto problems = validate(event); not problems.empty())
    {
        for (auto &problem : problems)
        {
            problem.file = kEventsFolder;
        }
        return std::unexpected(std::move(problems));
    }
    try
    {
        const auto id = eventIdFor(
            name, date, [this](std::string_view candidate) { return isTaken(root_ / kEventsFolder / candidate); });
        auto box = box_;
        box.current_event = id;
        const auto folder = eventFile(id).parent_path();
        createNewFolder(folder);
        // The problem names the file that failed, so the admin can point at it.
        auto failed = kEventsFolder / id;
        try
        {
            copyEventFiles(eventFolder(), folder);
            failed = relativeEventFile(id);
            writeFileAtomically(eventFile(id), toJson(event));
            syncFolder(root_ / kEventsFolder);
            failed = kBoxFile;
            writeBox(box);
        }
        catch (const fs::filesystem_error &error)
        {
            // A half-created event would show up in the list without ever having been chosen.
            // Only the folder this call created is removed.
            std::error_code ignored;
            fs::remove_all(folder, ignored);
            return std::unexpected(std::vector{problemIn(failed, error.code().message())});
        }
        catch (...)
        {
            std::error_code ignored;
            fs::remove_all(folder, ignored);
            throw;
        }
        box_ = std::move(box);
        event_ = std::move(event);
        box_broken_ = false;
        event_broken_ = false;
        problems_.clear();
        return id;
    }
    catch (const fs::filesystem_error &error)
    {
        return std::unexpected(std::vector{problemIn(kEventsFolder, error.code().message())});
    }
}

std::expected<void, std::vector<SettingsProblem>> SettingsStore::switchEvent(std::string_view id, BrokenFile broken)
{
    if (auto kept = keepsBrokenBox(broken))
    {
        return std::unexpected(std::vector{std::move(*kept)});
    }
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
    box_broken_ = false;
    event_broken_ = false;
    problems_.clear();
    return {};
}
} // namespace Pbox
