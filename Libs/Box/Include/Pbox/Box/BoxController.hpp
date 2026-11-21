// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Core/Camera.hpp>
#include <Pbox/Core/CameraSettings.hpp>
#include <Pbox/Core/DeviceSenders.hpp>
#include <Pbox/Core/Photobox.hpp>
#include <Pbox/Core/Runtime.hpp>
#include <Pbox/Core/WarningBoard.hpp>
#include <Pbox/Settings/PhotoboxConfig.hpp>
#include <Pbox/Settings/SettingsProblem.hpp>
#include <Pbox/Settings/SettingsStore.hpp>
#include <exec/any_sender_of.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>
#include "AdminRequests.hpp"
#include "DeviceStatusBoard.hpp"
#include "Devices.hpp"
#include "EventFonts.hpp"

namespace Pbox
{
/// What the controller works with. Only the folder, the threads and the camera are needed.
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
    /// Lists the printers for the admin. Empty asks CUPS. Tests list their own.
    std::function<std::vector<PrinterQueue>()> list_printers{};
    /// Lists one printer's paper sizes for the admin. Empty asks the printer through CUPS. Tests list their own.
    std::function<std::expected<std::vector<PaperSize>, std::string>(const std::string &destination)> list_paper{};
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
    /// True while the current event's file could not be read and is kept until the admin replaces it.
    bool event_broken{false};
    /// The PIN that opens the admin. Empty opens it at once. Nothing keeps it shut until box.json is fixed by hand.
    std::optional<std::string> menu_pin;
};

/**
 * Completes with the problems found. An empty list means the change was saved and applied.
 *
 * It completes stopped when the box shuts down first. The caller's stop does not end the wait.
 */
using ApplySender = ResultSender<std::vector<SettingsProblem>>;

/**
 * The assembled box: its settings, its devices and the Photobox that runs them.
 *
 * It owns the settings store and builds every device from box.json. An event
 * change goes to Photobox::configure(). A box change or an event switch waits
 * until the box is quiet, shuts the old devices down and then builds the new
 * ones, so they never share a port or a folder. Only one change runs at a
 * time, and one asked for meanwhile is refused, because the admin shows that
 * it is busy.
 *
 * The admin's other needs have their own classes, which live here so they share
 * the box's lifetime: deviceStatus() for the status page and adminRequests() for
 * what the pages ask of the box.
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

    /// The box guests use. It lives as long as the controller.
    Photobox &photobox();
    /// The settings as last saved. Safe from any thread.
    SettingsSnapshot snapshot() const;

    /// The rows of the status page. It lives as long as the controller.
    DeviceStatusBoard &deviceStatus();
    /// What the admin's pages ask of the box. It lives as long as the controller.
    AdminRequests &adminRequests();

    /**
     * Saves the event and applies it once the box is idle.
     *
     * Problems that remain after saving, such as a missing template, come
     * back too. When the buzzers' sessions changed, the box pauses once so
     * their lights follow. A broken event file is only replaced on purpose.
     */
    ApplySender applyEvent(EventSettings event, BrokenFile broken = BrokenFile::Keep);
    /**
     * Saves the box layer. A change to a device rebuilds all of them once the guests are done.
     *
     * The admin PIN alone rebuilds nothing.
     */
    ApplySender applyBox(BoxSettings box, BrokenFile broken = BrokenFile::Keep);
    /// Makes another event the current one and rebuilds the devices for its folder once the guests are done.
    ApplySender switchEvent(std::string id, BrokenFile broken = BrokenFile::Keep);
    /// Creates an event as a copy of the current one, switches to it and rebuilds the devices.
    ApplySender createEvent(std::string name,
                            std::optional<std::chrono::year_month_day> date,
                            BrokenFile broken = BrokenFile::Keep);

    /// What the admin can set on the camera, or null for a camera that has none.
    CameraSettings *cameraSettings() const;

    /// The box first, then every device together. The camera is main's. No other call is allowed afterwards.
    ShutdownSender shutdown();

  private:
    /// The problems, or nothing when the box shut down while the change waited for it.
    using Outcome = std::optional<std::vector<SettingsProblem>>;

    /// Runs one change at a time and refuses another meanwhile. Runs on the settings thread.
    stdexec::task<std::vector<SettingsProblem>> exclusive(stdexec::task<Outcome> change);
    stdexec::task<Outcome> applyEventNow(EventSettings event, BrokenFile broken);
    stdexec::task<Outcome> applyBoxNow(BoxSettings box, BrokenFile broken);
    stdexec::task<Outcome> switchEventNow(std::string id, BrokenFile broken);
    stdexec::task<Outcome> createEventNow(std::string name,
                                          std::optional<std::chrono::year_month_day> date,
                                          BrokenFile broken);
    /// Makes the box let go of the devices, shuts them down, builds the ones for the current settings and hands them
    /// over.
    stdexec::task<Outcome> replaceDevices();
    void forgetInOtherEvents(const std::vector<std::string> &removed);
    void forgetInOpenEvent();
    stdexec::task<void> shutDownAll(ShutdownSender requests_done);
    AdminRequestsOptions requestOptions();
    DeviceContext context() const;
    /// The event as the core runs it, with the Wi-Fi text of these devices.
    PreparedEvent prepare(const BuiltDevices &devices) const;
    void connectPresses(BuiltDevices &devices);
    void cutPresses(BuiltDevices &devices);
    void warnUnknownTriggers(const PhotoboxConfig &config, const BuiltDevices &devices) const;
    void giveCameraItsValues();
    void publishSnapshot(std::vector<SettingsProblem> problems);
    /// Takes the devices' channels back, so their last warnings stay while the devices change.
    void takeWarningsBack();
    /// Hands each device the channel it should hold, and takes it back where its warnings do not concern guests.
    /// Running it again changes nothing, so it may follow every settings change.
    void routeWarnings();

    BoxControllerOptions options_;
    // Only touched on the settings thread once the constructor is done.
    SettingsStore store_;
    EventFonts fonts_;
    AdminRequests requests_;
    // Before the devices, because their health reports come in here.
    DeviceStatusBoard device_status_;
    BuiltDevices devices_;
    std::map<std::string, std::string> buzzer_sessions_;
    // Whether a session of the saved event prints, so the printer's warnings concern guests.
    bool prints_{false};
    // The targets a saved box removed, until the storage that holds their uploads has stopped.
    std::vector<std::string> forget_targets_;
    bool busy_{false};
    std::optional<Photobox> photobox_;
    // Each holds its kind's channel only while no device does, such as while the devices change.
    WarningChannel printer_warnings_;
    WarningChannel storage_warnings_;
    mutable std::mutex snapshot_mutex_;
    SettingsSnapshot snapshot_;
    std::atomic_bool stopping_{false};
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
