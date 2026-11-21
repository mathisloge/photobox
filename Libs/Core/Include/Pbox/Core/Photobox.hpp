// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <exec/any_sender_of.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>
#include "Camera.hpp"
#include "DeviceSenders.hpp"
#include "GuestState.hpp"
#include "Lights.hpp"
#include "PhotoShare.hpp"
#include "PhotoStorage.hpp"
#include "Printer.hpp"
#include "Runtime.hpp"
#include "Session.hpp"

namespace Pbox
{
/// Timings and sessions for the box. Defaults suit a typical event.
struct PhotoboxConfig
{
    std::vector<SessionDescription> sessions;
    /// Tells events apart, so the photos of one are not shown at the next.
    std::string event_id{};
    GuestLook look{};
    std::chrono::seconds countdown{3};
    std::chrono::seconds preview_duration{6};
    /// How long the result stays at least while guests can download it.
    std::chrono::seconds download_duration{45};
    std::chrono::seconds capture_timeout{10};
    /// How long a session waits for a camera that went away before it ends.
    std::chrono::seconds camera_recovery_timeout{30};
    Size preview_size{1920, 1080};
    /// What each session id runs. A session without an entry cannot start.
    std::map<std::string, SessionFactory> session_types{};
    /// The session each buzzer starts, by buzzer id. A buzzer that is not listed does nothing.
    std::map<std::string, std::string> buzzers{};
    /// The Wi-Fi join code shown with a download, or empty without Wi-Fi.
    std::string wifi_join{};
    /// Whether a session of the event prints, so the printer's warnings concern guests.
    bool prints{false};
};

/// The devices that may change while the box runs, for example when the admin switches the event.
struct ServiceDevices
{
    /// Without a printer, no session offers prints.
    Printer *printer{nullptr};
    /// Without storage, photos are only shown and printed.
    PhotoStorage *storage{nullptr};
    /// Without a share, guests get no download. It needs storage, because it shares kept files.
    PhotoShare *share{nullptr};
    /// The buzzers the box lights, each with the session it starts.
    std::vector<BuzzerLink> buzzers{};
    /// The ring around the lens, which the box lights during a photo.
    CameraLight *camera_light{nullptr};
};

/// The devices the box works with. Only the camera is required, and it stays for the box's whole life.
struct PhotoboxDevices
{
    Camera &camera;
    ServiceDevices services{};
    /// The time photos are named after. Tests set a fixed one.
    std::function<std::chrono::system_clock::time_point()> wall_clock{[] { return std::chrono::system_clock::now(); }};
};

/// Completes with the devices that were in use, once the box let go of them. Stopped when the box shuts down first.
using DetachSender = ResultSender<ServiceDevices>;

/// Called on the core executor with every new state. It must not throw, because a failure there cannot be undone.
using StateObserver = std::function<void(const GuestState &)>;
/// Receives each preview once. It must not throw, for the same reason.
using PreviewObserver = std::move_only_function<void(Preview)>;

/**
 * Runs the box: starts sessions, passes on input and camera health, and goes
 * back to idle when a session ends.
 *
 * It does not know what a session does. Each kind of session brings its own
 * flow through the Session interface. All state lives on the core executor.
 * Public functions may be called from any thread and hop over to it, and
 * observers are called on it. The camera must be shut down before the box is
 * destroyed, because it reports its health into the box. The service devices
 * may only be shut down after the box, because its print jobs, the photos
 * being kept, their pages and the lights run on them. Devices that
 * detachDevices() handed back may be shut down at once.
 *
 * The storage reports its free space into the box, and the printer and the
 * storage report their warnings. The box lets go of them on the core before
 * it hands them back and before its own scope empties, so a device that
 * outlives the box never calls into it.
 */
class Photobox
{
  public:
    Photobox(Runtime runtime, PhotoboxDevices devices, PhotoboxConfig config);
    Photobox(const Photobox &) = delete;
    Photobox &operator=(const Photobox &) = delete;
    Photobox(Photobox &&) = delete;
    Photobox &operator=(Photobox &&) = delete;
    /// Terminates unless shutdown() has completed, because session work would outlive the box.
    ~Photobox();

    /**
     * A session button was tapped.
     *
     * Ignored unless the camera is ready and the id names a known session. A
     * running session is asked to make way first. One that is still busy keeps
     * running, and the start is ignored.
     */
    void startSession(std::string session_id);

    /// A tap on the screen. The running session decides what it means.
    void press();

    /**
     * A press of a session's buzzer.
     *
     * While idle it starts that session. The running session's own buzzer is
     * a press first, and starts the session anew when the press means nothing
     * to it. Another session's buzzer starts that session, like startSession().
     */
    void trigger(std::string session_id);

    /// A press of a buzzer device. It is a trigger() of the session the buzzer belongs to.
    void pressBuzzer(std::string buzzer_id);

    /**
     * Takes new settings, for example after the admin changed them.
     *
     * While idle they apply at once. A running session finishes with the
     * settings it started with, and the newest settings apply when it ends.
     */
    void configure(PhotoboxConfig config);

    /**
     * Lets go of the service devices, for example before the admin switches the event.
     *
     * It waits until the box is quiet: idle, with no session left and no
     * print job running, so nothing a guest started is cut short. The state
     * says paused from the call on, and no session starts until
     * attachDevices(). The devices it hands back are the caller's, who may
     * shut them down at once, so the new ones never share a port or a folder
     * with them. Safe from any thread. Only the box's shutdown stops the wait,
     * not the caller's stop. Detach once at a time, and before shutdown().
     */
    DetachSender detachDevices();

    /**
     * Takes the devices to use from now on, after detachDevices() completed, and ends the pause.
     *
     * The new devices get the current lights at once. Safe from any thread.
     * If even that fails, the box stays paused without devices until the
     * next attach.
     */
    void attachDevices(ServiceDevices next);

    /**
     * Holds back new sessions while the admin works, so a buzzer does not start one behind the menu.
     *
     * A running session goes on and takes its presses. Safe from any thread.
     */
    void holdStarts(bool hold);

    /// Every observer gets the current state right away and every change after it.
    void addObserver(StateObserver observer);

    /// Each preview reaches this observer before the state that refers to it.
    void setPreviewObserver(PreviewObserver observer);

    /**
     * Stops any running session, including a pending capture.
     *
     * The stop is requested as soon as this is called. The returned sender
     * completes once nothing is left running. No other call is allowed afterwards.
     */
    auto shutdown()
    {
        stopping_ = true;
        scope_.request_stop();
        // Spawned before the wait, so the scope only empties once the storage let go of the box.
        unfollowDevicesOnCore();
        return scope_.on_empty() | stdexec::then([this]() noexcept { finishShutdown(); });
    }

  private:
    class SessionHost;

    /// Where a warning comes from.
    enum class WarningPlace : std::uint8_t
    {
        Printer,
        Storage,
    };

    /// The warnings one place reported last.
    struct PlaceWarnings
    {
        /// Goes up on every follow and unfollow, so a report from an observer that was let go of is ignored.
        std::uint64_t generation{0};
        std::vector<GuestWarning> warnings;
        /// When each id was first raised here, so the older one comes first within one importance.
        std::map<std::string, std::uint64_t> raised;
    };

    template <class Function>
    void onCore(Function function);

    void handleStart(const std::string &session_id);
    void handleTrigger(const std::string &session_id);
    /// Starts the session while idle. Otherwise the running session is asked to make way first.
    void startOrHandOver(const std::string &session_id);
    /// Asks the running session to make way, then starts the new one without showing Idle in between.
    void handOver(const std::string &session_id);
    bool canStart(const std::string &session_id) const;
    void handlePrint(PrintJob job);
    void handleHealth(DeviceHealth health);
    void sessionPublished(SessionView view);
    void rememberShot(std::uint64_t preview_id);
    void sessionFinished(SessionHost &host);
    /// Destroys a session once it has ended and nothing it started is still running.
    void retireIfDone(SessionHost &host);
    /// Checks a host on a later turn of the core, when nothing of it is on the stack any more.
    void retireLater(SessionHost &host);
    std::uint64_t deliverPreview(PixelBuffer image);
    SessionTimings timings() const;
    /// Every path out of a session ends here, so the box can never get stuck outside Idle.
    void returnToIdle();
    /// Only called while idle, so no running session sees its settings change.
    void applyConfig(PhotoboxConfig config);
    void publish();
    /// Idle, with no session left and no print job running.
    bool quiet() const noexcept;
    stdexec::task<ServiceDevices> detachWhenQuiet();
    void finishShutdown() noexcept;
    /// Reads the storage's free space into the state and publishes only on a change. Without storage the last warning
    /// stays.
    void checkSpace();
    /// The storage's observer only hops to the core, because it runs on the storage's thread under its lock.
    void followSpace();
    /// Once this returns, the storage does not call into the box any more. On the core only.
    void unfollowSpace();
    /// The observers only hop to the core, because they run on the devices' threads.
    void followWarnings();
    /// Once this returns, neither device calls into the box any more, and their reports on the way are ignored. On the
    /// core only.
    void unfollowWarnings();
    /// Keeps the report unless it comes from an observer that was let go of, and publishes only on a change.
    void takeWarnings(WarningPlace place, std::uint64_t generation, std::vector<GuestWarning> warnings);
    /// Stores a place's set and remembers when each of its ids was first raised.
    void keepWarnings(WarningPlace place, std::vector<GuestWarning> warnings);
    /// Puts the warnings guests should see into the state without publishing it. Returns whether they changed.
    bool mergeWarnings();
    PlaceWarnings &warningsAt(WarningPlace place);
    /// Runs unfollowSpace() and unfollowWarnings() on the core even after the scope was asked to stop.
    void unfollowDevicesOnCore();

    Runtime runtime_;
    Camera &camera_;
    ServiceDevices services_;
    std::optional<LightDriver> lights_;
    // Copies sent to a printer that it has not finished yet. A detach waits for them.
    std::size_t print_jobs_{0};
    std::function<std::chrono::system_clock::time_point()> wall_clock_;
    PhotoboxConfig config_;
    // Settings that arrived during a session. Only the newest one is kept.
    std::optional<PhotoboxConfig> pending_config_;
    GuestState state_;
    // The printer's and the storage's last warnings. They stay while the devices change.
    std::array<PlaceWarnings, 2> warnings_{};
    // Counts up as warnings are raised, so they keep the order in which they came.
    std::uint64_t next_raise_{0};
    std::uint64_t next_capture_id_{1};
    // The running session and the ones that ended but still finish their work.
    std::list<std::unique_ptr<SessionHost>> hosts_;
    SessionHost *current_{nullptr};
    // Set while a session makes way for the next, so the box does not flash Idle in between.
    bool handing_over_{false};
    std::atomic_bool stopping_{false};
    std::vector<StateObserver> observers_;
    PreviewObserver preview_observer_;
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
