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
}
} // namespace

std::vector<SettingsProblem> validate(const EventSettings &event)
{
    std::vector<SettingsProblem> problems;

    if (event.countdown < std::chrono::seconds::zero())
    {
        add(problems, "countdown", "must not be negative");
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
    }

    for (const auto &[id, value] : event.camera)
    {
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
