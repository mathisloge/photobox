// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <Pbox/Core/CameraPhoto.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <Pbox/Core/Session.hpp>
#include <Pbox/Imaging/Image.hpp>
#include <stdexec/execution.hpp>

namespace Pbox
{
/// One photo, ready for the session.
struct TakenShot
{
    /// Decoded at screen size.
    PixelBuffer preview;
    /// Set when a slot was given, prepared at that slot's size.
    std::optional<EncodedImage> slot_photo;
    /// What the camera brought back, handed on as it is. A session that does not need it drops it.
    CameraPhoto original;
};

/// What ShotRunner tells its session.
struct ShotEvents
{
    /// The photo is in and decoded.
    std::move_only_function<void(TakenShot shot)> taken;
    /// The camera failed, did not answer in time, or sent a photo that cannot be read.
    std::move_only_function<void(std::string reason)> failed;
    /// The camera went away and did not come back within the recovery time.
    std::move_only_function<void()> gave_up;
};

/**
 * Takes one photo: countdown, capture and decoding.
 *
 * Sessions build on it, so every kind of session counts down and handles a
 * camera that drops out the same way. It writes the countdown and the camera
 * waits into the session's view and publishes it.
 */
class ShotRunner
{
  public:
    ShotRunner(SessionContext &context, SessionView &view, ShotEvents events);
    ShotRunner(const ShotRunner &) = delete;
    ShotRunner &operator=(const ShotRunner &) = delete;
    ShotRunner(ShotRunner &&) = delete;
    ShotRunner &operator=(ShotRunner &&) = delete;
    ~ShotRunner() = default;

    /// Counts down and takes a photo. With a slot size, the photo is also prepared for that slot.
    void start(std::optional<Size> slot);
    /// Pauses a countdown or a running capture until the camera is back.
    void cameraLost();
    /// Starts the shot over with a full countdown, because guests have usually turned away meanwhile.
    void cameraBack();

  private:
    void startCountdown();
    void waitForCamera();
    void tick();
    void capture();
    void startAttempt();
    void stopAttempt();
    void end();
    stdexec::task<void> attempt(std::uint64_t attempt, std::shared_ptr<stdexec::inplace_stop_source> stop);

    SessionContext &context_;
    SessionView &view_;
    ShotEvents events_;
    std::optional<Size> slot_;
    // True from start() until the shot is taken, failed or given up.
    bool active_{false};
    // True while the photo is decoded on the workers, when a camera loss no longer matters.
    bool decoding_{false};
    // Bumped whenever the shot moves on in a way that makes pending ticks and timers meaningless.
    std::uint64_t phase_{0};
    Clock::time_point next_tick_;
    // Taken from the first camera loss of a shot, so a camera that keeps dropping out cannot hold it forever.
    std::optional<Clock::time_point> recovery_deadline_;
    std::uint64_t next_attempt_id_{1};
    std::uint64_t current_attempt_{0};
    // An attempt may finish after a newer one started, so its stop source must
    // live as long as the attempt itself. Sharing it with the attempt does that.
    std::shared_ptr<stdexec::inplace_stop_source> attempt_stop_;
};
} // namespace Pbox
