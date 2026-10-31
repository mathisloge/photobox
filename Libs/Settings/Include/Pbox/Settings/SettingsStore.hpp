// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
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
    /**
     * What is wrong in the files, with paths relative to the root.
     *
     * Filled while opening and by a failed switch. A successful save forgets
     * the problems of the file it replaced.
     */
    std::span<const SettingsProblem> problems() const noexcept;

    /// Keeps the current event, which only switchEvent() changes. Throws std::filesystem::filesystem_error.
    void saveBox(BoxSettings box);
    /**
     * Saves the current event. Checks it first.
     *
     * @returns the problems when it is invalid or cannot be written. Nothing changes then.
     */
    std::expected<void, std::vector<SettingsProblem>> saveEvent(EventSettings event);
    /// Newest first, events without a date last.
    std::vector<EventSummary> events() const;
    /**
     * Creates an event and makes it the current one.
     *
     * It starts as a copy of the current event, except for the name, the date
     * and the camera values, which belong to the venue. Throws
     * std::invalid_argument when the new event would not be valid, for example
     * with an impossible date, and std::filesystem::filesystem_error when it
     * cannot be written. Nothing changes then.
     *
     * @returns the new event's folder name.
     */
    std::string createEvent(std::string name, std::optional<std::chrono::year_month_day> date);
    /**
     * Makes another event the current one.
     *
     * @returns the problems when the event is unknown, broken or invalid, or
     * when box.json cannot be written. Nothing changes then.
     */
    std::expected<void, std::vector<SettingsProblem>> switchEvent(std::string_view id);

  private:
    std::filesystem::path boxFile() const;
    std::filesystem::path eventFile(std::string_view id) const;
    bool eventExists(std::string_view id) const;
    std::expected<EventSettings, std::vector<SettingsProblem>> loadEvent(std::string_view id) const;
    void open();
    void writeBox(const BoxSettings &box) const;

    std::filesystem::path root_;
    BoxSettings box_;
    EventSettings event_;
    std::vector<SettingsProblem> problems_;
};
} // namespace Pbox
