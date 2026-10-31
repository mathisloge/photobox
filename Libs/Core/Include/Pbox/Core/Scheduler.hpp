// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <optional>
#include <utility>
#include <stdexec/execution.hpp>
#include "Executor.hpp"

namespace Pbox
{
/**
 * The one scheduler type the core uses.
 *
 * It wraps an Executor, so the same core code runs on real threads in the app
 * and in virtual time in tests. It satisfies exec::timed_scheduler.
 */
class ExecutorScheduler
{
  public:
    explicit ExecutorScheduler(Executor &executor) noexcept
        : executor_{&executor}
    {}

    Clock::time_point now() const noexcept
    {
        return executor_->now();
    }

    auto schedule() const noexcept
    {
        return ScheduleSender{executor_};
    }

    auto schedule_at(Clock::time_point when) const noexcept
    {
        return TimerSender{executor_, when};
    }

    auto schedule_after(Clock::duration delay) const noexcept
    {
        return TimerSender{executor_, executor_->now() + delay};
    }

    bool operator==(const ExecutorScheduler &) const noexcept = default;

  private:
    struct Env
    {
        Executor *executor;

        template <class Cpo>
        ExecutorScheduler query(stdexec::get_completion_scheduler_t<Cpo> /*unused*/) const noexcept
        {
            return ExecutorScheduler{*executor};
        }
    };

    template <class Receiver>
    struct ScheduleOperation
    {
        using operation_state_concept = stdexec::operation_state_t;

        Executor *executor;
        Receiver receiver;

        void start() & noexcept
        {
            executor->post([this] {
                if (stdexec::get_stop_token(stdexec::get_env(receiver)).stop_requested())
                {
                    stdexec::set_stopped(std::move(receiver));
                }
                else
                {
                    stdexec::set_value(std::move(receiver));
                }
            });
        }
    };

    struct ScheduleSender
    {
        using sender_concept = stdexec::sender_t;
        using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_stopped_t()>;

        Executor *executor;

        template <stdexec::receiver Receiver>
        ScheduleOperation<Receiver> connect(Receiver receiver) const noexcept
        {
            return {executor, std::move(receiver)};
        }

        Env get_env() const noexcept
        {
            return {executor};
        }
    };

    // Arming and every completion happen on the executor thread. A stop request
    // may arrive from any thread, so Executor::cancel decides the outcome. If
    // the cancel succeeds the timer never fires and the operation completes
    // stopped. Otherwise the timer fires and completes with a value.
    template <class Receiver>
    struct TimerOperation
    {
        using operation_state_concept = stdexec::operation_state_t;
        using StopToken = stdexec::stop_token_of_t<stdexec::env_of_t<Receiver>>;

        struct OnStop
        {
            TimerOperation *self;
            void operator()() const noexcept
            {
                self->requestStop();
            }
        };
        using StopCallback = stdexec::stop_callback_for_t<StopToken, OnStop>;

        TimerOperation(Executor *executor, Clock::time_point when, Receiver receiver) noexcept
            : executor{executor}
            , when{when}
            , receiver{std::move(receiver)}
        {}

        Executor *executor;
        Clock::time_point when;
        Receiver receiver;
        TimerId timer{};
        std::atomic_bool armed{false};
        std::atomic_bool stop_requested{false};
        std::optional<StopCallback> on_stop;

        void start() & noexcept
        {
            executor->post([this] { arm(); });
        }

        void arm() noexcept
        {
            on_stop.emplace(stdexec::get_stop_token(stdexec::get_env(receiver)), OnStop{this});
            timer = executor->postAt(when, [this] { fire(); });
            armed.store(true);
            if (stop_requested.load() and executor->cancel(timer))
            {
                completeStopped();
            }
        }

        void fire() noexcept
        {
            on_stop.reset();
            stdexec::set_value(std::move(receiver));
        }

        void requestStop() noexcept
        {
            stop_requested.store(true);
            if (armed.load() and executor->cancel(timer))
            {
                // Completing from inside the stop callback would destroy the
                // callback while it runs, so the completion is posted instead.
                executor->post([this] { completeStopped(); });
            }
        }

        void completeStopped() noexcept
        {
            on_stop.reset();
            stdexec::set_stopped(std::move(receiver));
        }
    };

    struct TimerSender
    {
        using sender_concept = stdexec::sender_t;
        using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_stopped_t()>;

        Executor *executor;
        Clock::time_point when;

        template <stdexec::receiver Receiver>
        TimerOperation<Receiver> connect(Receiver receiver) const noexcept
        {
            return TimerOperation<Receiver>{executor, when, std::move(receiver)};
        }

        Env get_env() const noexcept
        {
            return {executor};
        }
    };

    Executor *executor_;
};
} // namespace Pbox
