// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <filesystem>
#include <vector>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Sessions/CollageSession.hpp>
#include <Pbox/Settings/Settings.hpp>
#include <Pbox/Settings/SettingsProblem.hpp>

namespace Pbox
{
/// An event as the core runs it, and what kept parts of it from running.
struct PreparedEvent
{
    PhotoboxConfig config;
    /// Sessions named here are left out of the config. The other sessions still work.
    std::vector<SettingsProblem> problems;
    /// Whether a session of the event prints, so the printer's warnings concern guests.
    bool prints{false};
};

/**
 * Loads a collage's template from the event folder and measures its slots.
 *
 * Blocking file I/O. The problem's field is relative to the collage, such as
 * "template_file" or "slots", and its file is left empty for the caller.
 */
std::expected<CollagePlan, SettingsProblem> prepareCollagePlan(const CollageSettings &collage,
                                                               const std::filesystem::path &event_folder,
                                                               const EventSettings &event);

/// How a session offers prints, from its own settings and the event's confirm delay.
PrintRules printRules(const SessionSettings &session, const EventSettings &event);

/**
 * The sessions and timings of an event, as the core runs them.
 *
 * Collage templates are loaded from the event folder, which is blocking file
 * I/O. The preview size comes from the screen, not from the event.
 */
PreparedEvent toPhotoboxConfig(const EventSettings &event,
                               const std::filesystem::path &event_folder,
                               Size preview_size);
} // namespace Pbox
