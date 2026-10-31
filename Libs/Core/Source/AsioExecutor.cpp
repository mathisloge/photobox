// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Core/AsioExecutor.hpp"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <vector>
#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/steady_timer.hpp>
#include <pthread.h>

namespace Pbox
{
struct AsioExecutor::Impl
{
    boost::asio::io_context context;
    std::optional<boost::asio::executor_work_guard<boost::asio::io_context::executor_type>> work_guard{
        context.get_executor()};
    std::vector<std::thread> threads;
    std::atomic_bool stopped{false};
    std::once_flag stop_once;

    std::mutex timers_mutex;
    TimerId next_timer{1};
    std::unordered_map<TimerId, std::shared_ptr<boost::asio::steady_timer>> timers;

    // A timer only runs its task if it can still remove itself from the map.
    // That makes cancel() a reliable answer to "will this task ever run".
    bool claimTimer(TimerId id)
    {
        const std::scoped_lock lock{timers_mutex};
        return timers.erase(id) > 0;
    }
};

AsioExecutor::AsioExecutor(std::string thread_name, std::size_t thread_count)
    : impl_{std::make_unique<Impl>()}
{
    // Linux limits thread names to 15 characters plus the terminator.
    thread_name.resize(std::min<std::size_t>(thread_name.size(), 15));
    try
    {
        for (std::size_t i = 0; i < thread_count; ++i)
        {
            impl_->threads.emplace_back([this, thread_name] {
                pthread_setname_np(pthread_self(), thread_name.c_str());
                impl_->context.run();
            });
        }
    }
    catch (...)
    {
        // Threads that already started must be joined before they are destroyed.
        stop();
        throw;
    }
}

AsioExecutor::~AsioExecutor()
{
    stop();
}

void AsioExecutor::stop()
{
    // call_once makes a second caller wait until the threads are joined.
    std::call_once(impl_->stop_once, [this] {
        impl_->stopped = true;
        {
            const std::scoped_lock lock{impl_->timers_mutex};
            impl_->timers.clear();
        }
        impl_->work_guard.reset();
        impl_->context.stop();
        for (auto &thread : impl_->threads)
        {
            thread.join();
        }
    });
}

void AsioExecutor::post(Task task)
{
    if (impl_->stopped)
    {
        return;
    }
    boost::asio::post(impl_->context, [task = std::move(task)]() mutable { task(); });
}

TimerId AsioExecutor::postAt(Clock::time_point when, Task task)
{
    if (impl_->stopped)
    {
        return 0;
    }
    auto timer = std::make_shared<boost::asio::steady_timer>(impl_->context, when);
    TimerId id{};
    {
        const std::scoped_lock lock{impl_->timers_mutex};
        id = impl_->next_timer++;
        impl_->timers.emplace(id, timer);
    }
    timer->async_wait([this, id, timer, task = std::move(task)](const boost::system::error_code &error) mutable {
        if (not error and impl_->claimTimer(id))
        {
            task();
        }
    });
    return id;
}

bool AsioExecutor::cancel(TimerId id)
{
    std::shared_ptr<boost::asio::steady_timer> timer;
    {
        const std::scoped_lock lock{impl_->timers_mutex};
        const auto it = impl_->timers.find(id);
        if (it == impl_->timers.end())
        {
            return false;
        }
        timer = std::move(it->second);
        impl_->timers.erase(it);
    }
    boost::asio::post(impl_->context, [timer] { timer->cancel(); });
    return true;
}

Clock::time_point AsioExecutor::now() const
{
    return Clock::now();
}
} // namespace Pbox
