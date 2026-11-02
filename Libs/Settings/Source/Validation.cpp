// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Settings/Validation.hpp"
#include <algorithm>
#include <chrono>
#include <format>
#include <set>
#include <stdexcept>
#include <string_view>
#include <Pbox/Core/CameraSettings.hpp>
#include <Pbox/Net/Url.hpp>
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

// A file named in the settings must live in its folder, so the folder can be copied as a whole.
bool staysInsideItsFolder(const std::filesystem::path &file)
{
    // A name like "." or "templates/" points at a folder, not a file.
    const auto name = file.filename();
    return file.is_relative() and not file.has_root_name() and not name.empty() and name != "." and
           std::ranges::none_of(file, [](const std::filesystem::path &part) { return part == ".."; });
}

// The id goes into the upload queue file, where tabs and line breaks would break it.
bool isSafeId(std::string_view id)
{
    return std::ranges::all_of(
        id, [](char c) { return (c >= 'a' and c <= 'z') or (c >= '0' and c <= '9') or c == '-' or c == '_'; });
}

// Ids end up in files such as the upload queue, and in sessions that point at a device.
void requireId(std::vector<SettingsProblem> &problems,
               const std::string &field,
               const std::string &id,
               std::set<std::string_view> &ids)
{
    if (id.empty())
    {
        add(problems, field, "must not be empty");
    }
    else if (not isSafeId(id))
    {
        add(problems, field, "may only use a-z, 0-9, - and _");
    }
    else if (not ids.insert(id).second)
    {
        add(problems, field, std::format("'{}' is used twice", id));
    }
}

// The devices the box talks to and its own download server speak plain http only.
// The connection takes the address apart with the same rules, so nothing passes here that fails there.
bool readsAsHttpUrl(std::string_view url)
{
    try
    {
        parseHttpUrl(url);
        return true;
    }
    catch (const std::invalid_argument &)
    {
        return false;
    }
}

void requirePlainHttpUrl(std::vector<SettingsProblem> &problems, const std::string &field, const std::string &url)
{
    const auto before = problems.size();
    requireText(problems, field, url);
    if (not url.starts_with("http://"))
    {
        add(problems, field, "must start with http://");
        return;
    }
    // Text that is broken already has its problem, and one is enough for the admin to act on.
    if (problems.size() == before and not readsAsHttpUrl(url))
    {
        add(problems, field, "must be http:// and a name or IPv4 address, with no user name or query");
    }
}

// The limits come from Wi-Fi itself: a name holds 32 bytes and a WPA passphrase 8 to 63 characters.
void validateWifi(std::vector<SettingsProblem> &problems, const WifiSettings &wifi)
{
    requireText(problems, "wifi.ssid", wifi.ssid);
    if (wifi.ssid.empty())
    {
        add(problems, "wifi.ssid", "must not be empty");
    }
    else if (wifi.ssid.size() > 32)
    {
        add(problems, "wifi.ssid", "may be at most 32 bytes long");
    }
    // A WPA passphrase is printable ASCII, and phones refuse to join with anything else.
    // Checked first, so the length below counts characters.
    if (not std::ranges::all_of(wifi.password, [](char c) { return c >= ' ' and c <= '~'; }))
    {
        add(problems, "wifi.password", "may only use printable ASCII characters");
    }
    else if (not wifi.password.empty() and (wifi.password.size() < 8 or wifi.password.size() > 63))
    {
        add(problems, "wifi.password", "must be empty or 8 to 63 characters long");
    }
}

// Phones open the address as it is, and the box serves no https and no other path.
void validatePhoneDownload(std::vector<SettingsProblem> &problems, const PhoneDownloadSettings &download)
{
    const auto problems_before = problems.size();
    requirePlainHttpUrl(problems, "phone_download.address", download.address);
    // The link goes right after the address, so even a lone "/" would break it.
    if (problems.size() == problems_before and
        download.address.find('/', std::string_view{"http://"}.size()) != std::string::npos)
    {
        add(problems, "phone_download.address", "must not have a path or a trailing /");
    }
    if (download.port < 1 or download.port > 65535)
    {
        add(problems, "phone_download.port", "must be between 1 and 65535");
    }
}

void requireHttpUrl(std::vector<SettingsProblem> &problems, const std::string &field, std::string_view url)
{
    std::string_view scheme;
    for (const std::string_view candidate : {"https://", "http://"})
    {
        if (url.starts_with(candidate))
        {
            scheme = candidate;
            break;
        }
    }
    if (scheme.empty())
    {
        add(problems, field, "must start with https:// or http://");
    }
    else if (const auto host = url.substr(scheme.size()); host.empty() or host.starts_with('/'))
    {
        add(problems, field, "must name a server");
    }
    // Text that is broken gets its own problem below, and one is enough for the admin to act on.
    else if (simdjson::validate_utf8(url.data(), url.size()) and not readsAsHttpUrl(url))
    {
        add(problems, field, "must be a valid address, with no spaces, umlauts, user name or query");
    }
    requireText(problems, field, url);
}

void validateWebDav(std::vector<SettingsProblem> &problems, const std::string &path, const WebDavSettings &webdav)
{
    requireHttpUrl(problems, path + ".url", webdav.url);
    if (webdav.user.empty())
    {
        add(problems, path + ".user", "must not be empty");
    }
    requireText(problems, path + ".user", webdav.user);
    if (webdav.password.empty())
    {
        add(problems, path + ".password", "must not be empty");
    }
    requireText(problems, path + ".password", webdav.password);
    if (webdav.ca_file.has_value())
    {
        requireText(problems, path + ".ca_file", webdav.ca_file->generic_string());
        if (not staysInsideItsFolder(*webdav.ca_file))
        {
            add(problems, path + ".ca_file", "must be a file inside the data folder");
        }
    }
}

void validateStorageTarget(std::vector<SettingsProblem> &problems,
                           const std::string &path,
                           const StorageTargetSettings &target,
                           std::set<std::string_view> &ids)
{
    requireId(problems, path + ".id", target.id, ids);
    if (target.webdav.has_value())
    {
        validateWebDav(problems, path + ".webdav", *target.webdav);
    }
    else
    {
        add(problems, path, "choose a kind of target, such as webdav");
    }
}

void validateCollage(std::vector<SettingsProblem> &problems, const std::string &path, const CollageSettings &collage)
{
    requireText(problems, path + ".template_file", collage.template_file.generic_string());
    if (collage.template_file.empty())
    {
        add(problems, path + ".template_file", "must not be empty");
    }
    else if (not staysInsideItsFolder(collage.template_file))
    {
        add(problems, path + ".template_file", "must be a file inside the event folder");
    }
    if (collage.slots.empty())
    {
        add(problems, path + ".slots", "add at least one photo slot");
    }
    std::set<std::string_view> slots;
    for (std::size_t i = 0; i < collage.slots.size(); ++i)
    {
        const auto &slot = collage.slots[i];
        const auto field = std::format("{}.slots[{}]", path, i);
        requireText(problems, field, slot);
        if (slot.empty())
        {
            add(problems, field, "must not be empty");
        }
        else if (not slots.insert(slot).second)
        {
            add(problems, field, std::format("'{}' is used twice", slot));
        }
    }
}
} // namespace

std::vector<SettingsProblem> validate(const EventSettings &event)
{
    std::vector<SettingsProblem> problems;

    requireText(problems, "name", event.name);
    if (event.theme.title_font.has_value())
    {
        requireText(problems, "theme.title_font", event.theme.title_font->generic_string());
        if (not staysInsideItsFolder(*event.theme.title_font))
        {
            add(problems, "theme.title_font", "must be a file inside the event folder");
        }
    }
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
    requireTimeout(problems, "download_duration", event.download_duration);
    requireTimeout(problems, "capture_timeout", event.capture_timeout);
    requireTimeout(problems, "camera_recovery_timeout", event.camera_recovery_timeout);
    requireTimeout(problems, "shot_preview_duration", event.shot_preview_duration);
    requireTimeout(problems, "next_shot_timeout", event.next_shot_timeout);
    if (event.print_confirm_delay < std::chrono::seconds{1})
    {
        add(problems, "print_confirm_delay", "must be at least 1 second");
    }
    // Guests standing at the box would not wait any longer for their prints.
    else if (event.print_confirm_delay > std::chrono::seconds{60})
    {
        add(problems, "print_confirm_delay", "must be at most 60 seconds");
    }

    if (event.sessions.empty())
    {
        add(problems, "sessions", "add at least one session");
    }
    std::set<std::string_view> ids;
    std::set<std::string_view> triggers;
    for (std::size_t i = 0; i < event.sessions.size(); ++i)
    {
        const auto &session = event.sessions[i];
        std::set<std::string_view> own_triggers;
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
        // A few copies are a souvenir. More would empty the paper tray for one guest.
        if (session.max_copies < 1 or session.max_copies > 10)
        {
            add(problems, std::format("sessions[{}].max_copies", i), "must be between 1 and 10");
        }
        for (std::size_t t = 0; t < session.triggers.size(); ++t)
        {
            const auto &trigger = session.triggers[t];
            const auto field = std::format("sessions[{}].triggers[{}]", i, t);
            requireText(problems, field, trigger);
            if (trigger.empty())
            {
                add(problems, field, "must not be empty");
            }
            // It names a device from box.json, so it follows the same rule as the device's id.
            else if (not isSafeId(trigger))
            {
                add(problems, field, "may only use a-z, 0-9, - and _");
            }
            else if (not own_triggers.insert(trigger).second)
            {
                add(problems, field, std::format("'{}' is listed twice", trigger));
            }
            // A press must say which session to start, so a buzzer belongs to one session.
            else if (not triggers.insert(trigger).second)
            {
                add(problems, field, std::format("'{}' already starts another session", trigger));
            }
        }
        if (session.collage.has_value())
        {
            validateCollage(problems, std::format("sessions[{}].collage", i), *session.collage);
        }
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

bool isValidAdminPin(std::string_view pin)
{
    if (pin.empty())
    {
        return true;
    }
    return pin.size() >= 4 and pin.size() <= 8 and
           std::ranges::all_of(pin, [](char c) { return c >= '0' and c <= '9'; });
}

std::vector<SettingsProblem> validate(const BoxSettings &box)
{
    std::vector<SettingsProblem> problems;
    requireText(problems, "current_event", box.current_event);
    if (box.printer.has_value())
    {
        if (box.printer->destination.empty())
        {
            add(problems, "printer.destination", "must not be empty");
        }
        requireText(problems, "printer.destination", box.printer->destination);
        for (const auto &[name, value] : box.printer->options)
        {
            // A broken name cannot be shown in its own path, so it is reported on the options.
            requireText(problems, "printer.options", name);
            requireText(problems, std::format("printer.options.{}", name), value);
        }
        if (box.printer->options.contains(""))
        {
            add(problems, "printer.options", "option names must not be empty");
        }
    }
    std::set<std::string_view> target_ids;
    for (std::size_t i = 0; i < box.storage.size(); ++i)
    {
        validateStorageTarget(problems, std::format("storage[{}]", i), box.storage[i], target_ids);
    }
    std::set<std::string_view> device_ids;
    for (std::size_t i = 0; i < box.esphome.size(); ++i)
    {
        const auto path = std::format("esphome[{}]", i);
        requireId(problems, path + ".id", box.esphome[i].id, device_ids);
        requirePlainHttpUrl(problems, path + ".url", box.esphome[i].url);
    }
    if (not isValidAdminPin(box.admin_pin))
    {
        add(problems, "admin_pin", "must be empty or 4 to 8 digits");
    }
    if (box.wifi.has_value())
    {
        validateWifi(problems, *box.wifi);
    }
    if (box.phone_download.has_value())
    {
        validatePhoneDownload(problems, *box.phone_download);
    }
    return problems;
}
} // namespace Pbox
