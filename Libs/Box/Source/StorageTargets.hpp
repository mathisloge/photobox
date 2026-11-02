// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <vector>
#include <Pbox/Devices/WebDav/WebDavTarget.hpp>
#include <Pbox/Settings/Settings.hpp>
#include <Pbox/Storage/EventStorage.hpp>
#include "Pbox/Box/DeviceStatus.hpp"

namespace Pbox
{
/**
 * The storage targets box.json asks for, each built by its kind.
 *
 * A target that cannot be built, for example because of an address it cannot
 * use, is left out, logged and listed, so it never costs the event folder or
 * the other targets.
 *
 * @param settings The targets from box.json.
 * @param data_folder What a certificate file in the settings is relative to.
 * @param left_out Gets a row for each target that could not be built.
 */
std::vector<NamedTarget> makeStorageTargets(const std::vector<StorageTargetSettings> &settings,
                                            const std::filesystem::path &data_folder,
                                            std::vector<DeviceStatus> &left_out);

/// What a WebDAV target is built from, with its certificate file as a full path.
WebDavOptions webDavOptionsFrom(const WebDavSettings &settings, const std::filesystem::path &data_folder);
} // namespace Pbox
