// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <exec/async_scope.hpp>
#include "Camera.hpp"
#include "GuestState.hpp"
#include "Runtime.hpp"

namespace Pbox
{
struct PhotoboxConfig
{
    std::vector<SessionDescription> sessions;
    std::chrono::seconds countdown{3};
    std::chrono::seconds preview_duration{6};
    std::chrono::seconds capture_timeout{10};
    Size preview_size{1920, 1080};
};

using StateObserver = std::function<void(const GuestState &)>;
using PreviewObserver = std::move_only_function<void(Preview)>;

/**
 * Runs photo sessions: countdown, capture, preview and back to idle.
 *
 * All state lives on the core executor. Public functions may be called from
 * any thread and hop over to it, and observers are called on it.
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

    /// Ignored unless the box is idle and the id names a known session.
    void startSession(std::string session_id);

    /// The observer gets the current state right away and every change after it.
    void setObserver(StateObserver observer);

    /// Each preview reaches this observer before the state that refers to it.
    void setPreviewObserver(PreviewObserver observer);

    /// Stops any running session, including a pending capture. Completes once nothing is left running.
    auto shutdown()
    {
        scope_.request_stop();
        return scope_.on_empty() | stdexec::then([this]() noexcept { shut_down_ = true; });
    }

  private:
    template <class Function>
    void onCore(Function function);
    template <class Function>
    void onCoreAfter(Clock::duration delay, Function function);

    void handleStart(const std::string &session_id);
    void tick();
    void capture();
    void showPreview(PixelBuffer image);
    void returnToIdle();
    void publish();

    Runtime runtime_;
    Camera &camera_;
    PhotoboxConfig config_;
    GuestState state_;
    std::uint64_t next_capture_id_{1};
    StateObserver observer_;
    PreviewObserver preview_observer_;
    std::atomic_bool shut_down_{false};
    exec::async_scope scope_;
};
} // namespace Pbox
