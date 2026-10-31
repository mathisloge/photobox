// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Settings/Validation.hpp"
#include <algorithm>
#include <chrono>
#include <format>
#include <set>
#include <string_view>
#include <Pbox/Core/CameraSettings.hpp>
#include <simdjson.h>

namespace Pbox
{
namespace
{
// The curated id that drives the lens once. It has no value worth keeping.
constexpr std::string_view kAutofocus = "autofocus";

void add(std::vector<SettingsProblem> &problems, std::string field, std::string message)
{
    problems.push_back({.file = {}, .line = std::nullopt, .field = std::move(field), .message = std::move(message)});
}

void requireTimeout(std::vector<SettingsProblem> &problems, std::string_view field, std::chrono::seconds value)
{
    if (value < std::chrono::seconds{1})
    {
        add(problems, std::string{field}, "must be at least 1 second");
    }
    // Longer than any sensible wait, and far below where the core's clock arithmetic would overflow.
    else if (value > std::chrono::hours{1})
    {
        add(problems, std::string{field}, "must be at most 1 hour");
    }
}

// The JSON writer only accepts UTF-8, so text that is not would make a save fail later.
void requireText(std::vector<SettingsProblem> &problems, std::string field, std::string_view text)
{
    if (not simdjson::validate_utf8(text.data(), text.size()))
    {
        add(problems, std::move(field), "must be valid UTF-8 text");
    }
}
} // namespace

std::vector<SettingsProblem> validate(const EventSettings &event)
{
    std::vector<SettingsProblem> problems;

    requireText(problems, "name", event.name);
    // The file format writes four-digit years, so other years would not load again.
    if (event.date.has_value() and
        (not event.date->ok() or int{event.date->year()} < 0 or int{event.date->year()} > 9999))
    {
        add(problems, "date", "must be a real calendar date");
    }
    if (event.countdown < std::chrono::seconds::zero())
    {
        add(problems, "countdown", "must not be negative");
    }
    else if (event.countdown > std::chrono::seconds{60})
    {
        add(problems, "countdown", "must be at most 60 seconds");
    }
    requireTimeout(problems, "preview_duration", event.preview_duration);
    requireTimeout(problems, "capture_timeout", event.capture_timeout);
    requireTimeout(problems, "camera_recovery_timeout", event.camera_recovery_timeout);

    if (event.sessions.empty())
    {
        add(problems, "sessions", "add at least one session");
    }
    std::set<std::string_view> ids;
    for (std::size_t i = 0; i < event.sessions.size(); ++i)
    {
        const auto &session = event.sessions[i];
        if (session.id.empty())
        {
            add(problems, std::format("sessions[{}].id", i), "must not be empty");
        }
        else if (not ids.insert(session.id).second)
        {
            add(problems, std::format("sessions[{}].id", i), std::format("'{}' is used twice", session.id));
        }
        if (session.name.empty())
        {
            add(problems, std::format("sessions[{}].name", i), "must not be empty");
        }
        requireText(problems, std::format("sessions[{}].id", i), session.id);
        requireText(problems, std::format("sessions[{}].name", i), session.name);
    }

    for (const auto &[id, value] : event.camera)
    {
        requireText(problems, std::format("camera.{}", id), value);
        if (id == kAutofocus)
        {
            add(problems, std::format("camera.{}", id), "autofocus is an action and cannot be stored");
        }
        else if (not std::ranges::contains(kCuratedSettings, id))
        {
            add(problems, std::format("camera.{}", id), "not a camera setting the box knows");
        }
    }
    return problems;
}
} // namespace Pbox
