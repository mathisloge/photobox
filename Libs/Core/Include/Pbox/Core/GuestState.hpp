// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Imaging/Image.hpp>
#include "DeviceHealth.hpp"
#include "GuestWarning.hpp"

namespace Pbox
{
/// How many of the last presented photos guests see on the idle screen.
inline constexpr std::size_t kRecentShots{5};

/// A session guests can start, shown as one button in the session's colour.
struct SessionDescription
{
    std::string id;
    std::string name;
    std::uint32_t color_rgb{};
    /// Whether a buzzer on the box starts this session, so guests can be told about it.
    bool has_buzzer{false};
};

/// How the current event looks to guests. The colours are 0xRRGGBB.
struct GuestLook
{
    std::string event_name{};
    std::uint32_t paper_rgb{0xF2E9DC};
    std::uint32_t ink_rgb{0x2B1D17};
    std::uint32_t accent_rgb{0xC2185B};
    /// The event's own font file as a full path, or empty for the box's own.
    std::string title_font{};
    bool operator==(const GuestLook &) const = default;
};

/// Which screen guests see. A session picks the screens that fit its own flow.
enum class GuestScreen : std::uint8_t
{
    Idle,
    Countdown,
    Capturing,
    /// The finished photo or collage, with the print offer when there is one.
    Presentation,
    /// The camera went away during a session. Guests wait while it reconnects.
    WaitingForCamera,
    /// One photo of several stays big for a moment before the next one.
    ShotPreview,
    /// The session waits for a tap or a press, for example before the next photo of a collage.
    WaitingForPress,
    /// The session works on its result, for example renders a collage.
    Processing,
};

/// The copies guests asked for on the presentation screen.
struct PrintOffer
{
    /// Counted so far. They print once nobody adds another for confirm_delay.
    int copies{0};
    int max_copies{1};
    /// True once the copies went to the printer. The offer is over then.
    bool sent{false};
    /// The screen restarts its timer from this whenever copies changes.
    std::chrono::milliseconds confirm_delay{0};
    bool operator==(const PrintOffer &) const = default;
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
    /// Set while guests can ask for prints, or after they did.
    std::optional<PrintOffer> print{};
    /// Where each photo of a collage goes, in the order they are taken. Empty for a session without slots.
    std::vector<SlotBox> slot_boxes{};
    /// The collage's width over its height. 0 for a session without slots.
    double collage_aspect{0.0};
    /// How long the presentation stays from when next_round_revision last changed. 0 until it shows. The screen counts
    /// down on its own.
    std::chrono::milliseconds next_round_in{0};
    /// Raised each time next_round_in starts over, which may be with the same time.
    std::uint64_t next_round_revision{0};
};

/// What guests need to take the photos of the presented session home on their phone.
struct PhoneOffer
{
    /// The session's own page, and the text of its QR code.
    std::string download_url;
    /// The text of the Wi-Fi join code. Empty without Wi-Fi.
    std::string wifi_join;
    bool operator==(const PhoneOffer &) const = default;
};

/// Why guests are asked to tell the staff about the box's storage.
struct SpaceWarning
{
    /// The free bytes rounded down to 100 MB, when they are known.
    std::optional<std::uint64_t> free_bytes;
    /// The newest photo could not be saved.
    bool saves_failing{false};
    bool operator==(const SpaceWarning &) const = default;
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
    GuestLook look{};
    /// The presented photos of the last sessions, newest last, at most kRecentShots. Another event starts empty.
    std::vector<std::uint64_t> recent_preview_ids{};
    std::optional<std::string> active_session;
    /// What the running session shows, passed on as it is. Reset to its defaults while idle, where only screen counts.
    SessionView session{};
    /// Set while the running session presents and has a photo to download.
    std::optional<PhoneOffer> phone{};
    /// Set while the box waits to change its devices. Sessions do not start then.
    bool paused{false};
    /// Set while the admin works in the menu. No new session starts then, but a running one goes on.
    bool held{false};
    /// Connecting until the camera reports. Sessions only start while it is Ok.
    DeviceHealth camera_health{DeviceHealth::Connecting};
    /// Set while the free space is below kLowSpaceBytes or photos are not saved, so guests can tell the staff.
    std::optional<SpaceWarning> space_warning{};
    /// What the devices ask guests to tell the staff, most important first.
    std::vector<GuestWarning> warnings{};
    std::uint64_t revision{0};
};
} // namespace Pbox
