// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Imaging/Image.hpp>
#include <stdexec/execution.hpp>
#include "Camera.hpp"
#include "GuestState.hpp"
#include "Printer.hpp"
#include "Runtime.hpp"

namespace Pbox
{
/// The timings every session runs with. They come from the event and stay fixed while a session runs.
struct SessionTimings
{
    std::chrono::seconds countdown{3};
    std::chrono::seconds preview_duration{6};
    /// How long the result stays at least while guests can take it to their phone, which takes two scans.
    std::chrono::seconds download_duration{45};
    std::chrono::seconds capture_timeout{10};
    /// How long a session waits for a camera that went away before it ends.
    std::chrono::seconds camera_recovery_timeout{30};
    Size preview_size{1920, 1080};
};

/**
 * What the box offers a running session.
 *
 * Everything a session starts through after() and run() belongs to it. That
 * work is stopped when the session ends, and the session is only destroyed
 * once all of it is done. A session's coroutines and timers may therefore use
 * the session freely. All calls happen on the core.
 */
class SessionContext
{
  public:
    SessionContext() = default;
    SessionContext(const SessionContext &) = delete;
    SessionContext &operator=(const SessionContext &) = delete;
    SessionContext(SessionContext &&) = delete;
    SessionContext &operator=(SessionContext &&) = delete;
    virtual ~SessionContext() = default;

    virtual Runtime runtime() const = 0;
    virtual Camera &camera() = 0;
    /// True while the camera can take photos, so a session can wait before it starts a shot.
    virtual bool cameraReady() const = 0;
    virtual const SessionTimings &timings() const = 0;

    /// Runs the action on the core after the delay, unless the session has ended by then.
    virtual void after(std::chrono::milliseconds delay, std::move_only_function<void()> action) = 0;
    /// Runs work that starts on the core, so it resumes there after every await. An error ends the session.
    virtual void run(stdexec::task<void> work) = 0;

    /**
     * Saves a photo and hands it back once it is safe.
     *
     * The part tells the session's photos apart, such as "photo" or "shot-2".
     * The raw is the RAW the camera saved next to the JPEG, or nothing, as
     * for a rendered collage. It is written next to the JPEG under the same
     * stem with its own extension, and only the JPEG comes back. A RAW that
     * cannot be written never affects the returned JPEG, and the shot still
     * counts as kept.
     * It never fails: a photo that cannot be written is reported by the
     * storage, and the image still comes back. The wait is not cut short when
     * the session ends, so a photo that is being written is always finished.
     * Await it only from work started by run(), because it resumes on the core
     * and updates the session's download page there.
     */
    virtual stdexec::task<EncodedImage> keep(EncodedImage image, std::optional<RawPhoto> raw, std::string part) = 0;

    /// True when the box has a printer, so a session can offer prints.
    virtual bool canPrint() const = 0;
    /// True once a photo of this session can be downloaded to a phone.
    virtual bool sharing() const = 0;
    /// The job belongs to the box from now on, so it still prints after the session ended.
    virtual void print(PrintJob job) = 0;

    virtual void publish(SessionView view) = 0;
    /// Hands a preview to the screen and returns the id a view refers to it by.
    virtual std::uint64_t deliverPreview(PixelBuffer image) = 0;
    /// Ends the session, and the box goes back to idle.
    virtual void finish() = 0;
    /// True once the session has ended. Nothing it does reaches guests after that.
    virtual bool ended() const noexcept = 0;
};

/**
 * One kind of session, such as a single photo or a collage.
 *
 * The box only starts it and passes on input and camera health. Everything
 * else, from countdowns to rendering, is the session's own business. All
 * calls happen on the core.
 */
class Session
{
  public:
    Session() = default;
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    Session(Session &&) = delete;
    Session &operator=(Session &&) = delete;
    virtual ~Session() = default;

    virtual void start() = 0;
    /**
     * A tap or a press of the session's buzzer while it runs.
     *
     * Returns false when the press means nothing right now. For a press of the
     * session's own buzzer, the box then tries to start the session anew.
     */
    virtual bool press() = 0;
    /**
     * Another session wants to start.
     *
     * A session that only shows its result hands off what guests asked for,
     * finishes and returns true. A session that is still busy returns false
     * and keeps running.
     */
    virtual bool makeWay() = 0;
    virtual void cameraLost() = 0;
    virtual void cameraBack() = 0;
};

/// Creates a session for one run. The context outlives the session.
using SessionFactory = std::function<std::unique_ptr<Session>(SessionContext &context)>;
} // namespace Pbox
