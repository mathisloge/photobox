// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <string>
#include "Executor.hpp"

namespace Pbox
{
/**
 * Runs tasks on its own named threads using asio.
 *
 * Use one thread for the core so its state never needs locks, and a few
 * threads for blocking work.
 */
class AsioExecutor final : public Executor
{
  public:
    explicit AsioExecutor(std::string thread_name, std::size_t thread_count = 1);
    ~AsioExecutor() override;

    /**
     * Cancels all timers, drops queued tasks and joins the threads.
     *
     * Anything waiting on this executor never completes afterwards, so owners
     * must drain their async work before stopping it. Calling it twice is fine.
     * It must not be called from one of the executor's own threads, because it
     * joins them.
     */
    void stop();

    void post(Task task) override;
    TimerId postAt(Clock::time_point when, Task task) override;
    bool cancel(TimerId id) override;
    Clock::time_point now() const override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace Pbox
