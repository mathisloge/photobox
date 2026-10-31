// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Imaging/Image.hpp>
#include "DeviceHealth.hpp"

namespace Pbox
{
/// A session guests can start, shown as one button in the session's colour.
struct SessionDescription
{
    std::string id;
    std::string name;
    std::uint32_t color_rgb{};
};

/// Which screen guests see. A session picks the screens that fit its own flow.
enum class GuestScreen : std::uint8_t
{
    Idle,
    Countdown,
    Capturing,
    Preview,
    /// The camera went away during a session. Guests wait while it reconnects.
    WaitingForCamera,
    /// One photo of several stays big for a moment before the next one.
    ShotPreview,
    /// The session waits for a tap or a press, for example before the next photo of a collage.
    WaitingForPress,
    /// The session works on its result, for example renders a collage.
    Processing,
};

/// What a running session shows. The box adds the session list and the camera health around it.
struct SessionView
{
    /// Never Idle, because a session that has nothing to show has ended.
    GuestScreen screen{GuestScreen::Countdown};
    int countdown_remaining{0};
    /// The photo being taken, counted from 1. 0 when the session takes no photos.
    int shot{0};
    int shots{0};
    std::optional<std::uint64_t> preview_id{};
    /// The previews of this session's photos so far. The screen may only keep the newest ones.
    std::vector<std::uint64_t> shot_preview_ids{};
};

/// A preview is delivered once per capture and moved to its receiver, which owns it from then on.
struct Preview
{
    std::uint64_t capture_id{};
    PixelBuffer image;
};

/**
 * What guests should see right now.
 *
 * It is published after every change and must stay cheap to copy, so images
 * are delivered separately and only referred to by id.
 */
struct GuestState
{
    GuestScreen screen{GuestScreen::Idle};
    std::vector<SessionDescription> sessions;
    std::optional<std::string> active_session;
    /// What the running session shows, passed on as it is. Reset to its defaults while idle, where only screen counts.
    SessionView session{};
    /// Connecting until the camera reports. Sessions only start while it is Ok.
    DeviceHealth camera_health{DeviceHealth::Connecting};
    std::uint64_t revision{0};
};
} // namespace Pbox
