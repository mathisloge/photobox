// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Core/Camera.hpp>
#include <Pbox/Core/CameraSettings.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Core/Runtime.hpp>
#include <Pbox/Settings/PhotoboxConfig.hpp>
#include <Pbox/Settings/SettingsProblem.hpp>
#include <Pbox/Settings/SettingsStore.hpp>
#include <exec/any_sender_of.hpp>
#include <exec/async_scope.hpp>
#include <exec/task.hpp>
#include "Devices.hpp"

namespace Pbox
{
struct BoxControllerOptions
{
    std::filesystem::path data_folder;
    Runtime runtime;
    /// Settings files are read and written here, and devices are built here, because both block.
    ExecutorScheduler settings_thread;
    ExecutorScheduler printer_thread;
    ExecutorScheduler storage_thread;
    Camera &camera;
    /// Gets the event's camera values. Null when the camera has none to set, as in tests.
    CameraSettings *camera_settings{nullptr};
    Size preview_size{1920, 1080};
    /// Tests build fake devices here.
    std::function<BuiltDevices(const DeviceContext &)> build_devices = buildDevices;
    std::function<std::chrono::system_clock::time_point()> wall_clock{[] { return std::chrono::system_clock::now(); }};
};

/// A copy of the settings for the admin. Safe to take from any thread.
struct SettingsSnapshot
{
    BoxSettings box;
    EventSettings event;
    std::string event_id;
    std::vector<EventSummary> events;
    /// What was wrong in the files at start, or what the last apply left.
    std::vector<SettingsProblem> problems;
    bool box_broken{false};
};

/// Completes with the problems found. An empty list means the change was saved and applied.
using ApplySender = exec::any_sender<
    exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(std::vector<SettingsProblem>),
                                                      stdexec::set_error_t(std::exception_ptr),
                                                      stdexec::set_stopped_t()>,
                       StopQuery>>;

/**
 * The assembled box: its settings, its devices and the Photobox that runs them.
 *
 * It owns the settings store and builds every device from box.json. An event
 * change goes to Photobox::configure(). A box change or an event switch
 * builds new devices, swaps them in once the box is quiet, and then shuts the
 * old ones down. Only one change runs at a time, and one asked for meanwhile
 * is refused, because the admin shows that it is busy.
 */
class BoxController
{
  public:
    /// Reads the settings, builds the devices and the box. Blocks, so main calls it before the window shows.
    explicit BoxController(BoxControllerOptions options);
    BoxController(const BoxController &) = delete;
    BoxController &operator=(const BoxController &) = delete;
    BoxController(BoxController &&) = delete;
    BoxController &operator=(BoxController &&) = delete;
    /// Terminates unless shutdown() has completed, because device work would outlive the devices.
    ~BoxController();

    Photobox &photobox();
    SettingsSnapshot snapshot() const;

    /// Saves the event and applies it once the box is idle. Template problems after saving come back too.
    ApplySender applyEvent(EventSettings event);
    ApplySender applyBox(BoxSettings box, BrokenFile broken = BrokenFile::Keep);
    ApplySender switchEvent(std::string id, BrokenFile broken = BrokenFile::Keep);
    ApplySender createEvent(std::string name,
                            std::optional<std::chrono::year_month_day> date,
                            BrokenFile broken = BrokenFile::Keep);

    /// The box first, then every device together. The camera is main's. No other call is allowed afterwards.
    ShutdownSender shutdown();

  private:
    /// The problems, or nothing when the box shut down while the change waited for it.
    using Outcome = std::optional<std::vector<SettingsProblem>>;

    /// Runs one change at a time and refuses another meanwhile. Runs on the settings thread.
    exec::task<std::vector<SettingsProblem>> exclusive(exec::task<Outcome> change);
    exec::task<Outcome> applyEventNow(EventSettings event);
    exec::task<Outcome> applyBoxNow(BoxSettings box, BrokenFile broken);
    exec::task<Outcome> switchEventNow(std::string id, BrokenFile broken);
    exec::task<Outcome> createEventNow(std::string name,
                                       std::optional<std::chrono::year_month_day> date,
                                       BrokenFile broken);
    /// Builds the devices for the current settings and swaps them in.
    exec::task<Outcome> replaceDevices();
    /// The box's swap, with its stop turned into nothing, so the caller can tidy up first.
    exec::task<std::optional<ServiceDevices>> swap(ServiceDevices next);
    exec::task<void> shutDownAll();
    DeviceContext context() const;
    /// The event as the core runs it, with the Wi-Fi text of these devices.
    PreparedEvent prepare(const BuiltDevices &devices) const;
    void connectPresses(BuiltDevices &devices);
    void cutPresses(BuiltDevices &devices);
    void warnUnknownTriggers(const PhotoboxConfig &config, const BuiltDevices &devices) const;
    void giveCameraItsValues();
    void publishSnapshot(std::vector<SettingsProblem> problems);

    BoxControllerOptions options_;
    // Only touched on the settings thread once the constructor is done.
    SettingsStore store_;
    BuiltDevices devices_;
    // New devices while their swap waits. A shutdown then stops them as well.
    std::optional<BuiltDevices> incoming_;
    std::map<std::string, std::string> buzzer_sessions_;
    bool busy_{false};
    std::optional<Photobox> photobox_;
    mutable std::mutex snapshot_mutex_;
    SettingsSnapshot snapshot_;
    std::atomic_bool stopping_{false};
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
