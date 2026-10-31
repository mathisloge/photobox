// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstdint>
#include <functional>

namespace Pbox
{
using Clock = std::chrono::steady_clock;
using Task = std::move_only_function<void()>;
using TimerId = std::uint64_t;

/**
 * The place where core work runs.
 *
 * The core never talks to threads or timers directly. Production code runs on
 * asio, while tests use a manual executor with virtual time. All functions are
 * thread-safe.
 */
class Executor
{
  public:
    Executor() = default;
    Executor(const Executor &) = delete;
    Executor &operator=(const Executor &) = delete;
    Executor(Executor &&) = delete;
    Executor &operator=(Executor &&) = delete;
    virtual ~Executor() = default;

    virtual void post(Task task) = 0;
    virtual TimerId postAt(Clock::time_point when, Task task) = 0;

    /**
     * Stops a timer from running.
     *
     * Returns true only if the task had not started and now never will. The
     * scheduler relies on this to decide which side completes a waiting
     * operation.
     */
    virtual bool cancel(TimerId id) = 0;

    virtual Clock::time_point now() const = 0;
};
} // namespace Pbox
