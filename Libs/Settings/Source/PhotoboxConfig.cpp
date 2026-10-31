// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Settings/PhotoboxConfig.hpp"
#include <Pbox/Sessions/SingleSession.hpp>

namespace Pbox
{
PhotoboxConfig toPhotoboxConfig(const EventSettings &event, Size preview_size)
{
    PhotoboxConfig config;
    config.sessions.reserve(event.sessions.size());
    for (const auto &session : event.sessions)
    {
        // Collage sessions need their template loaded first, which the next step adds.
        if (session.collage.has_value())
        {
            continue;
        }
        config.sessions.push_back({.id = session.id, .name = session.name, .color_rgb = session.color.rgb});
        config.session_types.emplace(session.id, singleSession());
    }
    config.countdown = event.countdown;
    config.preview_duration = event.preview_duration;
    config.capture_timeout = event.capture_timeout;
    config.camera_recovery_timeout = event.camera_recovery_timeout;
    config.preview_size = preview_size;
    return config;
}
} // namespace Pbox
