// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/ManualExecutor.hpp"
#include <algorithm>
#include <utility>

namespace Pbox::Testing
{
std::size_t ManualExecutor::runReady()
{
    std::size_t count{0};
    while (runOne(now()))
    {
        ++count;
    }
    return count;
}

std::size_t ManualExecutor::advanceBy(Clock::duration duration)
{
    const auto target = now() + std::max(duration, Clock::duration::zero());
    std::size_t count{runReady()};
    while (true)
    {
        {
            const std::scoped_lock lock{mutex_};
            if (timers_.empty() or std::get<0>(timers_.begin()->first) > target)
            {
                now_ = target;
                break;
            }
            now_ = std::max(now_, std::get<0>(timers_.begin()->first));
        }
        count += runReady();
    }
    return count + runReady();
}

bool ManualExecutor::runOne(Clock::time_point limit)
{
    Task task;
    {
        const std::scoped_lock lock{mutex_};
        if (not ready_.empty())
        {
            task = std::move(ready_.front());
            ready_.pop_front();
        }
        else if (not timers_.empty() and std::get<0>(timers_.begin()->first) <= limit)
        {
            auto node = timers_.extract(timers_.begin());
            task = std::move(node.mapped());
        }
        else
        {
            return false;
        }
    }
    // Tasks run outside the lock because they usually post more work.
    task();
    return true;
}

std::size_t ManualExecutor::pendingTimers() const
{
    const std::scoped_lock lock{mutex_};
    return timers_.size();
}

void ManualExecutor::post(Task task)
{
    const std::scoped_lock lock{mutex_};
    ready_.push_back(std::move(task));
}

TimerId ManualExecutor::postAt(Clock::time_point when, Task task)
{
    const std::scoped_lock lock{mutex_};
    const auto id = next_timer_++;
    timers_.emplace(TimerKey{when, sequence_++, id}, std::move(task));
    return id;
}

bool ManualExecutor::cancel(TimerId id)
{
    const std::scoped_lock lock{mutex_};
    const auto it = std::ranges::find_if(timers_, [id](const auto &entry) { return std::get<2>(entry.first) == id; });
    if (it == timers_.end())
    {
        return false;
    }
    timers_.erase(it);
    return true;
}

Clock::time_point ManualExecutor::now() const
{
    const std::scoped_lock lock{mutex_};
    return now_;
}
} // namespace Pbox::Testing
