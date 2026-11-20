// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Core/CaptureMode.hpp>
#include <Pbox/Core/PrintMode.hpp>

/**
 * @file
 * The two settings layers. The member names are the names in the JSON files,
 * and the member order is the order they are written in.
 */

namespace Pbox
{
/// A colour, written as "#RRGGBB" in the settings files.
struct Color
{
    std::uint32_t rgb{};
    bool operator==(const Color &) const = default;
};

/// A session that takes several photos and puts them into a template.
struct CollageSettings
{
    /// The Inkscape SVG, relative to the event folder so the event stays self-contained.
    std::filesystem::path template_file;
    /// The ids of the template's photo slots, in the order the photos are taken.
    std::vector<std::string> slots;
    /// Whether the next photo's countdown starts on its own or waits for a press.
    CaptureMode capture{CaptureMode::Automatic};
    bool operator==(const CollageSettings &) const = default;
};

/// One button on the idle screen and what it starts.
struct SessionSettings
{
    /// Stays the same when the name changes, so triggers can refer to it.
    std::string id;
    std::string name;
    Color color{0xC2185B};
    PrintMode print{PrintMode::OnRequest};
    /// The most copies guests can ask for in one session.
    int max_copies{3};
    /// The ids of the buzzers that start this session, from box.json.
    std::vector<std::string> triggers{};
    /// Set for a collage. A session without it takes a single photo.
    std::optional<CollageSettings> collage{};
    bool operator==(const SessionSettings &) const = default;
};

/// How an event looks to guests.
struct EventTheme
{
    Color paper{0xF2E9DC};
    Color ink{0x2B1D17};
    Color accent{0xC2185B};
    /// The script font for the event's name, relative to the event folder. Without one the box's own is used.
    std::optional<std::filesystem::path> title_font{};
    bool operator==(const EventTheme &) const = default;
};

/// Everything that belongs to one occasion. Each event has its own folder.
struct EventSettings
{
    std::string name{"Mein Event"};
    std::optional<std::chrono::year_month_day> date;
    EventTheme theme{};
    std::chrono::seconds countdown{3};
    std::chrono::seconds preview_duration{6};
    /// How long the result stays at least while guests can download it, which takes them two scans.
    std::chrono::seconds download_duration{45};
    std::chrono::seconds capture_timeout{15};
    /// How long a session waits for a camera that went away before it ends.
    std::chrono::seconds camera_recovery_timeout{30};
    /// How long each collage photo stays big before the next one.
    std::chrono::seconds shot_preview_duration{2};
    /// How long a manual collage waits for the next press before it ends.
    std::chrono::seconds next_shot_timeout{60};
    /// How long after the last added copy the copies print.
    std::chrono::seconds print_confirm_delay{4};
    std::vector<SessionSettings> sessions{{.id = "single", .name = "Einzelfoto", .color = {0xC2185B}}};
    /// Camera values by curated setting id, applied every time the camera connects.
    std::map<std::string, std::string> camera;
    bool operator==(const EventSettings &) const = default;
};

/// The printer the box sends its prints to. It is set up beforehand with CUPS's own tools.
struct PrinterSettings
{
    /// A CUPS queue name, or an IPP address for a printer CUPS does not know.
    std::string destination;
    /// CUPS options sent with every job, such as "media".
    std::map<std::string, std::string> options;
    bool operator==(const PrinterSettings &) const = default;
};

/// A WebDAV folder the box copies its photos into, such as one in Nextcloud.
struct WebDavSettings
{
    /// The full address of the folder. The box makes one folder per event in it.
    std::string url;
    std::string user;
    /// For Nextcloud an app password, so the account password never sits on the box.
    std::string password;
    /// A certificate authority to trust instead of the system's, relative to the data folder.
    std::optional<std::filesystem::path> ca_file{};
    bool operator==(const WebDavSettings &) const = default;
};

/// What an ESPHome device in the box is for.
enum class EspHomeKind : std::uint8_t
{
    /// A button guests press, with a light that shows what a press does.
    Buzzer,
    /// The light ring around the camera lens.
    CameraLight,
};

/// A device that runs ESPHome and is reached over its own web server.
struct EspHomeSettings
{
    /// Sessions name their buzzers by this.
    std::string id;
    EspHomeKind kind{EspHomeKind::Buzzer};
    /// Such as "http://photobox-trigger-1.local".
    std::string url;
    bool operator==(const EspHomeSettings &) const = default;
};

/// One place besides the event folder where photos are copied to.
struct StorageTargetSettings
{
    /// Names the target in the upload queue, so it must not change while uploads wait.
    std::string id;
    std::optional<WebDavSettings> webdav{};
    bool operator==(const StorageTargetSettings &) const = default;
};

/// The Wi-Fi guests join to reach the box. Its join QR code shows on the presentation screen.
struct WifiSettings
{
    std::string ssid;
    /// Empty for an open network. Guests see it in the join code on purpose.
    std::string password;
    bool operator==(const WifiSettings &) const = default;
};

/// Where guests open their photos on their phone.
struct PhoneDownloadSettings
{
    /// What the QR code points at, such as "http://192.168.4.1:8080". It must be the box's address on the guests'
    /// network.
    std::string address;
    /// Where the box listens. It differs from the address's port only when a router forwards it.
    int port{8080};
    bool operator==(const PhoneDownloadSettings &) const = default;
};

/// Everything that belongs to the hardware and travels with the box.
struct BoxSettings
{
    /// The folder name of the event guests see.
    std::string current_event{};
    /// Runs the fake camera, so the box can be tried without one.
    bool developer_mode{false};
    /// Without a printer, no session offers prints.
    std::optional<PrinterSettings> printer{};
    /// Every photo is copied to all of these in the background.
    std::vector<StorageTargetSettings> storage{};
    /// The buzzers and the light ring around the camera.
    std::vector<EspHomeSettings> esphome{};
    /// Without it, guests get no Wi-Fi join code.
    std::optional<WifiSettings> wifi{};
    /// Without it, guests get no download code.
    std::optional<PhoneDownloadSettings> phone_download{};
    /// The digits that open the admin menu. Empty opens it at once, so a fresh box can be set up.
    std::string admin_pin{};
    /// Leaves every photo on the camera's memory card too, as a second copy.
    bool keep_photos_on_camera{false};
    bool operator==(const BoxSettings &) const = default;
};
} // namespace Pbox
