// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <Pbox/Core/PhotoShare.hpp>
#include <Pbox/Settings/Settings.hpp>

namespace Pbox
{
/// What guests need to take their photos home, built from box.json.
struct PhoneDownload
{
    /// Null when phone download is not set up, or when it cannot start.
    std::unique_ptr<PhotoShare> share;
    /// The text of the Wi-Fi join code, or empty without Wi-Fi.
    std::string wifi_join;
};

/**
 * Starts serving the event's photos to phones, as box.json asks for.
 *
 * A server that cannot start, for example because its port is taken, is
 * logged and left out, so it never stops the box.
 */
PhoneDownload makePhoneDownload(const BoxSettings &box, const std::filesystem::path &event_folder);
} // namespace Pbox
