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

/// Which screen guests see. Each session moves through them in this order.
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
    int countdown_remaining{0};
    std::optional<std::uint64_t> preview_id;
    /// The photo being taken, counted from 1. 0 while idle.
    int shot{0};
    /// How many photos the running session takes. 0 while idle.
    int shots{0};
    /// The previews of this session's photos so far, so the screen can stack them.
    std::vector<std::uint64_t> shot_preview_ids;
    /// Connecting until the camera reports. Sessions only start while it is Ok.
    DeviceHealth camera_health{DeviceHealth::Connecting};
    std::uint64_t revision{0};
};
} // namespace Pbox
