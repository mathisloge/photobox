// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Settings/PhotoboxConfig.hpp"
#include <format>
#include <Pbox/Sessions/SingleSession.hpp>

namespace Pbox
{
std::expected<CollagePlan, SettingsProblem> prepareCollagePlan(const CollageSettings &collage,
                                                               const std::filesystem::path &event_folder,
                                                               const EventSettings &event)
{
    const auto fail = [](std::string field, std::string message) {
        return std::unexpected(SettingsProblem{
            .file = {}, .line = std::nullopt, .field = std::move(field), .message = std::move(message)});
    };
    auto loaded = CollageTemplate::load(event_folder / collage.template_file);
    if (not loaded.has_value())
    {
        return fail("template_file", std::move(loaded.error()));
    }
    auto slots = loaded->slots(collage.slots);
    if (not slots.has_value())
    {
        return fail("slots", std::move(slots.error()));
    }
    return CollagePlan{.collage = std::move(*loaded),
                       .slots = std::move(*slots),
                       .capture = collage.capture,
                       .shot_preview_duration = event.shot_preview_duration,
                       .next_shot_timeout = event.next_shot_timeout};
}

PrintRules printRules(const SessionSettings &session, const EventSettings &event)
{
    return {.mode = session.print, .max_copies = session.max_copies, .confirm_delay = event.print_confirm_delay};
}

PreparedEvent toPhotoboxConfig(const EventSettings &event, const std::filesystem::path &event_folder, Size preview_size)
{
    PreparedEvent prepared;
    auto &config = prepared.config;
    // Problems name the event file the way the settings store does.
    const auto event_file = std::filesystem::path{"events"} / event_folder.filename() / "event.json";
    for (std::size_t i = 0; i < event.sessions.size(); ++i)
    {
        const auto &session = event.sessions[i];
        SessionFactory type;
        if (session.collage.has_value())
        {
            auto plan = prepareCollagePlan(*session.collage, event_folder, event);
            if (not plan.has_value())
            {
                // Only this session is left out, so the box still runs the others.
                auto problem = std::move(plan.error());
                problem.file = event_file;
                problem.field = std::format("sessions[{}].collage.{}", i, problem.field);
                prepared.problems.push_back(std::move(problem));
                continue;
            }
            plan->print = printRules(session, event);
            type = collageSession(std::move(*plan));
        }
        else
        {
            type = singleSession(printRules(session, event));
        }
        config.sessions.push_back({.id = session.id, .name = session.name, .color_rgb = session.color.rgb});
        // Only a session the box runs makes the printer matter to guests.
        prepared.prints = prepared.prints or session.print != PrintMode::Off;
        for (const auto &buzzer : session.triggers)
        {
            config.buzzers.emplace(buzzer, session.id);
        }
        config.session_types.emplace(session.id, std::move(type));
    }
    config.event_id = event_folder.filename().string();
    config.look = {.event_name = event.name,
                   .paper_rgb = event.theme.paper.rgb,
                   .ink_rgb = event.theme.ink.rgb,
                   .accent_rgb = event.theme.accent.rgb,
                   .title_font = event.theme.title_font.has_value() ? (event_folder / *event.theme.title_font).string()
                                                                    : std::string{}};
    config.countdown = event.countdown;
    config.preview_duration = event.preview_duration;
    config.download_duration = event.download_duration;
    config.capture_timeout = event.capture_timeout;
    config.camera_recovery_timeout = event.camera_recovery_timeout;
    config.preview_size = preview_size;
    return prepared;
}
} // namespace Pbox
