// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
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
#include <exec/async_scope.hpp>
#include "Camera.hpp"
#include "GuestState.hpp"
#include "Runtime.hpp"
#include "Session.hpp"

namespace Pbox
{
/// Timings and sessions for the box. Defaults suit a typical event.
struct PhotoboxConfig
{
    std::vector<SessionDescription> sessions;
    std::chrono::seconds countdown{3};
    std::chrono::seconds preview_duration{6};
    std::chrono::seconds capture_timeout{10};
    /// How long a session waits for a camera that went away before it ends.
    std::chrono::seconds camera_recovery_timeout{30};
    Size preview_size{1920, 1080};
    /// What each session id runs. A session without an entry cannot start.
    std::map<std::string, SessionFactory> session_types{};
};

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
 * destroyed, because it reports its health into the box.
 */
class Photobox
{
  public:
    Photobox(Runtime runtime, Camera &camera, PhotoboxConfig config);
    Photobox(const Photobox &) = delete;
    Photobox &operator=(const Photobox &) = delete;
    Photobox(Photobox &&) = delete;
    Photobox &operator=(Photobox &&) = delete;
    /// Terminates unless shutdown() has completed, because session work would outlive the box.
    ~Photobox();

    /// Ignored unless the box is idle, the camera is ready and the id names a known session.
    void startSession(std::string session_id);

    /// A tap or a press of the running session's buzzer. The session decides what it means.
    void press();

    /**
     * Takes new settings, for example after the admin changed them.
     *
     * While idle they apply at once. A running session finishes with the
     * settings it started with, and the newest settings apply when it ends.
     */
    void configure(PhotoboxConfig config);

    /// The observer gets the current state right away and every change after it.
    void setObserver(StateObserver observer);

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
        return scope_.on_empty() | stdexec::then([this]() noexcept { finishShutdown(); });
    }

  private:
    class SessionHost;

    template <class Function>
    void onCore(Function function);

    void handleStart(const std::string &session_id);
    void handleHealth(DeviceHealth health);
    void sessionPublished(SessionView view);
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
    void finishShutdown() noexcept;

    Runtime runtime_;
    Camera &camera_;
    PhotoboxConfig config_;
    // Settings that arrived during a session. Only the newest one is kept.
    std::optional<PhotoboxConfig> pending_config_;
    GuestState state_;
    std::uint64_t next_capture_id_{1};
    // The running session and the ones that ended but still finish their work.
    std::list<std::unique_ptr<SessionHost>> hosts_;
    SessionHost *current_{nullptr};
    std::atomic_bool stopping_{false};
    StateObserver observer_;
    PreviewObserver preview_observer_;
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
