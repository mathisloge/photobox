// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>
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
#include "FileImport.hpp"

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
using ApplySender = exec::any_sender<
    exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(std::vector<SettingsProblem>),
                                                      stdexec::set_error_t(std::exception_ptr),
                                                      stdexec::set_stopped_t()>,
                       StopQuery>>;

/// Where a file the admin picked is copied to, so the settings that name it stay self-contained.
enum class ImportPlace : std::uint8_t
{
    /// Collage templates, into the event's "templates" folder.
    Templates,
    /// Certificates for storage targets, into the data folder's "certificates" folder, because they belong to the box.
    Certificates,
    /// Fonts for the event's look, into the event's "fonts" folder.
    Fonts,
};

/// Completes with the printers the admin can choose from.
using QueuesSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(std::vector<PrinterQueue>),
                                                                       stdexec::set_error_t(std::exception_ptr),
                                                                       stdexec::set_stopped_t()>,
                                        StopQuery>>;

/// Completes with a printer's paper sizes, or with why it could not be asked.
using PaperSender = exec::any_sender<exec::any_receiver<
    stdexec::completion_signatures<stdexec::set_value_t(std::expected<std::vector<PaperSize>, std::string>),
                                   stdexec::set_error_t(std::exception_ptr),
                                   stdexec::set_stopped_t()>,
    StopQuery>>;

/// Completes with the copy's path relative to the event folder or the data folder, or with why it failed.
using ImportSender = exec::any_sender<exec::any_receiver<
    stdexec::completion_signatures<stdexec::set_value_t(std::expected<std::filesystem::path, std::string>),
                                   stdexec::set_error_t(std::exception_ptr),
                                   stdexec::set_stopped_t()>,
    StopQuery>>;

/// Completes with the ids of a template's photo slots in document order, or with why it cannot be read.
using SlotsSender = exec::any_sender<exec::any_receiver<
    stdexec::completion_signatures<stdexec::set_value_t(std::expected<std::vector<std::string>, std::string>),
                                   stdexec::set_error_t(std::exception_ptr),
                                   stdexec::set_stopped_t()>,
    StopQuery>>;

/// Completes with a collage filled with test patterns, or with why it cannot be made.
using PreviewSender = exec::any_sender<
    exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(std::expected<EncodedImage, std::string>),
                                                      stdexec::set_error_t(std::exception_ptr),
                                                      stdexec::set_stopped_t()>,
                       StopQuery>>;

/**
 * The assembled box: its settings, its devices and the Photobox that runs them.
 *
 * It owns the settings store and builds every device from box.json. An event
 * change goes to Photobox::configure(). A box change or an event switch waits
 * until the box is quiet, shuts the old devices down and then builds the new
 * ones, so they never share a port or a folder. Only one change runs at a
 * time, and one asked for meanwhile is refused, because the admin shows that
 * it is busy.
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

    /// One row per device, the camera first, then the devices in use, then the ones left out. Safe from any thread.
    std::vector<DeviceStatus> status() const;
    /**
     * Called on any thread when a row changed, so the admin reads status() again.
     *
     * Set it before the admin shows the page, and clear it before the admin
     * goes away. It may run while a device holds a lock of its own, so it must
     * not block. A change in the waiting photos says nothing, so the page reads
     * status() now and then as well.
     */
    void setStatusObserver(std::move_only_function<void()> changed);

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

    /// The printers set up in CUPS, asked on the settings thread, because CUPS may answer slowly.
    QueuesSender printerQueues();
    /// One printer's paper sizes, asked on the settings thread.
    PaperSender paperSizes(std::string destination);
    /// Copies a picked file to its place, on the settings thread, where the settings files are written too.
    ImportSender importFile(std::filesystem::path source, ImportPlace place);

    /// Reads a template's slots on the settings thread. The path is relative to the event folder.
    SlotsSender templateSlots(std::filesystem::path relative);

    /**
     * Fills each chosen slot of a collage with a test pattern and renders it on the settings thread.
     *
     * The result is at most 800 pixels on its longer side, because it only has to show on the admin's screen.
     */
    PreviewSender previewCollage(CollageSettings collage);

    /// What the admin can set on the camera, or null for a camera that has none.
    CameraSettings *cameraSettings() const;

    /// Queues every photo of the event for one storage target again. Safe to call from any thread.
    void resend(std::string target_id);

    /// The box first, then every device together. The camera is main's. No other call is allowed afterwards.
    ShutdownSender shutdown();

  private:
    /// The problems, or nothing when the box shut down while the change waited for it.
    using Outcome = std::optional<std::vector<SettingsProblem>>;

    /// Runs one change at a time and refuses another meanwhile. Runs on the settings thread.
    exec::task<std::vector<SettingsProblem>> exclusive(exec::task<Outcome> change);
    exec::task<Outcome> applyEventNow(EventSettings event, BrokenFile broken);
    exec::task<Outcome> applyBoxNow(BoxSettings box, BrokenFile broken);
    exec::task<Outcome> switchEventNow(std::string id, BrokenFile broken);
    exec::task<Outcome> createEventNow(std::string name,
                                       std::optional<std::chrono::year_month_day> date,
                                       BrokenFile broken);
    /// Makes the box let go of the devices, shuts them down, builds the ones for the current settings and hands them
    /// over.
    exec::task<Outcome> replaceDevices();
    /// The box's detach, with its stop turned into false, so the caller can tidy up first.
    exec::task<bool> detach();
    void forgetInOtherEvents(const std::vector<std::string> &removed);
    void forgetInOpenEvent();
    exec::task<void> shutDownAll();
    DeviceContext context() const;
    /// Makes the current event's fonts known to collage renders. A file that is no font only costs a line in the log.
    void loadEventFonts();
    /// The event as the core runs it, with the Wi-Fi text of these devices.
    PreparedEvent prepare(const BuiltDevices &devices) const;
    void connectPresses(BuiltDevices &devices);
    void cutPresses(BuiltDevices &devices);
    void warnUnknownTriggers(const PhotoboxConfig &config, const BuiltDevices &devices) const;
    void giveCameraItsValues();
    void publishSnapshot(std::vector<SettingsProblem> problems);
    /// Lists the rows of these devices and follows their health. Runs where the devices are built.
    void followStatusOf(BuiltDevices &devices);
    /// Drops the rows of devices that are about to stop, so their last reports change nothing.
    void forgetDeviceRows();
    void setHealth(std::uint64_t generation, const std::string &name, DeviceKind kind, DeviceHealth health);
    void statusChanged();

    BoxControllerOptions options_;
    // Only touched on the settings thread once the constructor is done.
    SettingsStore store_;
    BuiltDevices devices_;
    std::map<std::string, std::string> buzzer_sessions_;
    // The targets a saved box removed, until the storage that holds their uploads has stopped.
    std::vector<std::string> forget_targets_;
    // lunasvg cannot forget a font, so a font it already got must not be added again with every change of devices.
    std::set<std::filesystem::path> known_fonts_;
    bool busy_{false};
    std::optional<Photobox> photobox_;
    mutable std::mutex snapshot_mutex_;
    SettingsSnapshot snapshot_;
    mutable std::mutex status_mutex_;
    std::vector<DeviceStatus> rows_;
    // Each set of devices gets its own number, so a late report from an old set is ignored.
    std::uint64_t rows_generation_{0};
    // Only read for the waiting photos. Empty while the devices change.
    PhotoStorage *storage_for_status_{nullptr};
    std::mutex status_observer_mutex_;
    std::move_only_function<void()> status_observer_;
    std::atomic_bool stopping_{false};
    // Ends a printer listing that waits on CUPS, as soon as a shutdown is asked for.
    std::stop_source listing_stop_;
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
