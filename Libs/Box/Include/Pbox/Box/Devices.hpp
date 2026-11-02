// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/Buzzer.hpp>
#include <Pbox/Core/CameraLight.hpp>
#include <Pbox/Core/PhotoShare.hpp>
#include <Pbox/Core/PhotoStorage.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Core/Printer.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <Pbox/Settings/Settings.hpp>
#include <exec/task.hpp>
#include "DeviceStatus.hpp"

namespace Pbox
{
/// Where the devices of one event are built.
struct DeviceContext
{
    const BoxSettings &box;
    std::filesystem::path event_folder;
    std::string event_id;
    ExecutorScheduler printer_thread;
    ExecutorScheduler storage_thread;
    /// Files named in box.json are relative to this.
    std::filesystem::path data_folder{};
    /// Storage targets the admin removed, whose waiting uploads go now.
    std::vector<std::string> forget_targets{};
};

/// Every device box.json asks for, each owned here, and the ones that could not be built.
struct BuiltDevices
{
    std::unique_ptr<Printer> printer;
    std::unique_ptr<PhotoStorage> storage;
    std::unique_ptr<PhotoShare> share;
    /// Each with the id that sessions name it by.
    std::vector<std::pair<std::string, std::unique_ptr<Buzzer>>> buzzers;
    std::unique_ptr<CameraLight> camera_light;
    /// The light's id from box.json, which its status row shows.
    std::string camera_light_id;
    /// The text of the Wi-Fi join code, or empty without Wi-Fi.
    std::string wifi_join;
    /// One line per device that was left out, as the status page shows it.
    std::vector<DeviceStatus> left_out;

    /// What the box uses of these, with each buzzer linked to the session that the map gives it.
    ServiceDevices services(const std::map<std::string, std::string> &buzzer_sessions) const;
};

/**
 * The real devices, from their kind tables.
 *
 * A device that cannot be built is left out, logged and listed in left_out,
 * never thrown. Building may block, for example on a port or a name lookup.
 */
BuiltDevices buildDevices(const DeviceContext &context);

/**
 * Cuts the buzzers' presses off, asks every device to stop, then waits for all of them.
 *
 * Asking all first means the slowest device sets the wait, not their sum.
 */
exec::task<void> shutDownDevices(BuiltDevices devices);
} // namespace Pbox
