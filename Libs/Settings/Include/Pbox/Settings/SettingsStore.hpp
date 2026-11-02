// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "Settings.hpp"
#include "SettingsProblem.hpp"

namespace Pbox
{
/// The box's own settings, relative to the settings folder. Its problems name this file.
inline const std::filesystem::path kBoxFile{"box.json"};

/// Whether a call may write over a box.json that could not be read.
enum class BrokenFile : std::uint8_t
{
    /// It stays, so a hand edit is never lost by accident.
    Keep,
    /// The admin confirmed that the file may go.
    Replace,
};

/// One event as the admin lists it.
struct EventSummary
{
    std::string id;
    std::string name;
    std::optional<std::chrono::year_month_day> date;
    /// False when its file cannot be read. The name is then the folder name.
    bool readable{true};
    bool operator==(const EventSummary &) const = default;
};

/**
 * The settings folder: box.json and one folder per event under events/.
 *
 * Mistakes in the files never stop the box. They are listed in problems(),
 * and the box runs on defaults for that layer. A file that failed to load is
 * never written automatically, so a hand edit is not lost before someone
 * fixes it. All calls do blocking file I/O.
 */
class SettingsStore
{
  public:
    /// Throws std::filesystem::filesystem_error only when the folder cannot be created or written.
    explicit SettingsStore(std::filesystem::path root);

    /// The box layer. Its current_event always names the event in event().
    const BoxSettings &box() const noexcept;
    /// The event guests see.
    const EventSettings &event() const noexcept;
    /// The folder name of the event in event().
    const std::string &currentEventId() const noexcept;
    /// Where the current event keeps its file, and later its templates, fonts and photos.
    std::filesystem::path eventFolder() const;
    /// The folder of any event, such as one from events().
    std::filesystem::path eventFolder(const std::string &id) const;
    /**
     * What is wrong in the files, with paths relative to the root.
     *
     * Filled while opening. A failed save or switch only returns its own
     * problems. A successful save forgets the problems of the file it replaced.
     */
    std::span<const SettingsProblem> problems() const noexcept;
    /// True when box.json was there but could not be read. The box then runs on defaults.
    bool boxBroken() const noexcept;
    /// True when the current event's file was there but could not be read. The event then runs on defaults.
    bool eventBroken() const noexcept;
    /**
     * The PIN that opens the admin menu. Empty opens it at once, so a fresh box can be set up.
     *
     * A box.json with mistakes runs on defaults, but the PIN it holds still
     * counts and is kept when the file is replaced. Nothing means box.json
     * gave no PIN the pad can type, for example because it is no JSON at all,
     * and the menu stays shut until the file is fixed by hand.
     */
    std::optional<std::string> menuPin() const;

    /**
     * Saves the box layer. Checks it first.
     *
     * Keeps the current event, which only switchEvent() changes.
     *
     * @returns the problems when it is invalid, when box.json is broken and
     * not to be replaced, or when it cannot be written. Nothing changes then.
     */
    std::expected<void, std::vector<SettingsProblem>> saveBox(BoxSettings box, BrokenFile broken = BrokenFile::Keep);
    /**
     * Saves the current event. Checks it first.
     *
     * @returns the problems when it is invalid, when its file is broken and
     * not to be replaced, or when it cannot be written. Nothing changes then.
     */
    std::expected<void, std::vector<SettingsProblem>> saveEvent(EventSettings event,
                                                                BrokenFile broken = BrokenFile::Keep);
    /// Newest first, events without a date last.
    std::vector<EventSummary> events() const;
    /**
     * Creates an event and makes it the current one.
     *
     * It starts as a copy of the current event, except for the name, the date
     * and the camera values, which belong to the venue.
     *
     * @returns the new event's folder name, or the problems when it would not
     * be valid, for example with an impossible date, when box.json is broken
     * and not to be replaced, or when it cannot be written. Nothing changes then.
     */
    std::expected<std::string, std::vector<SettingsProblem>> createEvent(
        std::string name, std::optional<std::chrono::year_month_day> date, BrokenFile broken = BrokenFile::Keep);
    /**
     * Makes another event the current one.
     *
     * @returns the problems when the event is unknown, broken or invalid, when
     * box.json is broken and not to be replaced, or when it cannot be written.
     * Nothing changes then.
     */
    std::expected<void, std::vector<SettingsProblem>> switchEvent(std::string_view id,
                                                                  BrokenFile broken = BrokenFile::Keep);

  private:
    std::filesystem::path boxFile() const;
    std::filesystem::path eventFile(std::string_view id) const;
    bool eventExists(std::string_view id) const;
    std::expected<EventSettings, std::vector<SettingsProblem>> loadEvent(std::string_view id) const;
    void open();
    void writeBox(const BoxSettings &box) const;
    /// The problem a write over a broken box.json gets, unless the admin allows it.
    std::optional<SettingsProblem> keepsBrokenBox(BrokenFile broken) const;

    std::filesystem::path root_;
    BoxSettings box_;
    EventSettings event_;
    std::vector<SettingsProblem> problems_;
    bool box_broken_{false};
    bool event_broken_{false};
    // True when a broken box.json gave no PIN the pad can type.
    bool box_pin_unknown_{false};
};
} // namespace Pbox
