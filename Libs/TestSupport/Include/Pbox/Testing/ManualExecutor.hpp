// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <tuple>
#include <Pbox/Core/Executor.hpp>
#include <Pbox/Core/Runtime.hpp>

namespace Pbox::Testing
{
/**
 * An executor that only runs when the test tells it to.
 *
 * Time is virtual, so a test can step through an hour-long countdown in
 * microseconds and always sees the same order of events.
 */
class ManualExecutor final : public Executor
{
  public:
    ManualExecutor() = default;

    /// Runs posted tasks and timers that are already due, until none are left.
    std::size_t runReady();

    /**
     * Moves virtual time forward and runs everything that becomes due.
     *
     * Time jumps from one deadline to the next, so a timer sees the time it
     * asked for and timers posted along the way still fire inside the window.
     * Time never moves backwards, so a negative duration only runs ready work.
     */
    std::size_t advanceBy(Clock::duration duration);

    std::size_t pendingTimers() const;

    void post(Task task) override;
    TimerId postAt(Clock::time_point when, Task task) override;
    bool cancel(TimerId id) override;
    Clock::time_point now() const override;

  private:
    // Ordered by deadline, then by posting order for equal deadlines.
    using TimerKey = std::tuple<Clock::time_point, std::uint64_t, TimerId>;

    bool runOne(Clock::time_point limit);

    mutable std::mutex mutex_;
    Clock::time_point now_{};
    std::uint64_t sequence_{0};
    TimerId next_timer_{1};
    std::deque<Task> ready_;
    std::map<TimerKey, Task> timers_;
};

/// One manual executor for both core and workers, so tests are fully deterministic.
struct ManualRuntime
{
    ManualExecutor executor;

    Runtime runtime()
    {
        return Runtime{.core = ExecutorScheduler{executor}, .workers = ExecutorScheduler{executor}};
    }
};
} // namespace Pbox::Testing
