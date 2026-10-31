// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <exec/async_scope.hpp>
#include <exec/task.hpp>
#include "Camera.hpp"
#include "GuestState.hpp"
#include "Runtime.hpp"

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
};

/// Called on the core executor with every new state. It must not throw, because a failure there cannot be undone.
using StateObserver = std::function<void(const GuestState &)>;
/// Receives each preview once. It must not throw, for the same reason.
using PreviewObserver = std::move_only_function<void(Preview)>;

/**
 * Runs photo sessions: countdown, capture, preview and back to idle.
 *
 * All state lives on the core executor. Public functions may be called from
 * any thread and hop over to it, and observers are called on it. The camera
 * must be shut down before the box is destroyed, because it reports its health
 * into the box.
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
        return scope_.on_empty() | stdexec::then([this]() noexcept { shut_down_ = true; });
    }

  private:
    template <class Function>
    void onCore(Function function);
    template <class Function>
    void onCoreAt(Clock::time_point deadline, Function function);

    void handleStart(const std::string &session_id);
    void startCountdown();
    void handleHealth(DeviceHealth health);
    void tick();
    void capture();
    void startCaptureAttempt();
    void stopCaptureAttempt();
    exec::task<void> captureAttempt(std::uint64_t attempt, std::shared_ptr<stdexec::inplace_stop_source> stop);
    void showPreview(PixelBuffer image);
    /// Every path out of a session ends here, so the box can never get stuck outside Idle.
    void returnToIdle();
    /// Only called while idle, so no running session sees its settings change.
    void applyConfig(PhotoboxConfig config);
    void publish();

    Runtime runtime_;
    Camera &camera_;
    PhotoboxConfig config_;
    // Settings that arrived during a session. Only the newest one is kept.
    std::optional<PhotoboxConfig> pending_config_;
    GuestState state_;
    std::uint64_t next_capture_id_{1};
    Clock::time_point next_tick_;
    // Bumped whenever a session moves on in a way that makes pending ticks and
    // timers meaningless, for example when it starts waiting for the camera.
    std::uint64_t phase_{0};
    // Taken from the first camera loss of a shot and kept until the shot ends,
    // so a camera that keeps dropping out cannot hold a session forever.
    std::optional<Clock::time_point> recovery_deadline_;
    std::uint64_t next_attempt_id_{1};
    std::uint64_t current_attempt_{0};
    // An attempt may finish after a newer one started, so its stop source must
    // live as long as the attempt itself. Sharing it with the attempt does that.
    std::shared_ptr<stdexec::inplace_stop_source> attempt_stop_;
    std::atomic_bool stopping_{false};
    StateObserver observer_;
    PreviewObserver preview_observer_;
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
