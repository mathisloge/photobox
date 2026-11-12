// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <stdexec/execution.hpp>
#include "Executor.hpp"

namespace Pbox
{
namespace Detail
{
// Shared by the declared completions and the real ones, so that the two always agree.
template <class Env>
concept CannotBeStopped = stdexec::unstoppable_token<stdexec::stop_token_of_t<Env>>;
} // namespace Detail

/**
 * The one scheduler type the core uses.
 *
 * It wraps an Executor, so the same core code runs on real threads in the app
 * and in virtual time in tests. It satisfies exec::timed_scheduler.
 */
class ExecutorScheduler
{
  public:
    using scheduler_concept = stdexec::scheduler_t;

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
        return TimerSender{executor_, Deadline{when}};
    }

    auto schedule_after(Clock::duration delay) const noexcept
    {
        return TimerSender{executor_, Deadline{delay}};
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
                if constexpr (Detail::CannotBeStopped<stdexec::env_of_t<Receiver>>)
                {
                    stdexec::set_value(std::move(receiver));
                }
                else if (stdexec::get_stop_token(stdexec::get_env(receiver)).stop_requested())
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

        // A stop is only declared where the receiver can ask for one. stdexec::task needs that, because its way back
        // to this scheduler must not fail.
        template <class, class ReceiverEnv>
        static consteval auto get_completion_signatures() noexcept
        {
            if constexpr (Detail::CannotBeStopped<ReceiverEnv>)
            {
                return stdexec::completion_signatures<stdexec::set_value_t()>{};
            }
            else
            {
                return stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_stopped_t()>{};
            }
        }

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

    // A relative delay is turned into a deadline only when the operation
    // starts. That keeps stored and repeated timers from firing early.
    using Deadline = std::variant<Clock::time_point, Clock::duration>;

    // Three parties touch a timer operation: arm() on the executor, the timer
    // firing on any executor thread, and a stop request from any thread.
    // Executor::cancel decides whether the outcome is "fired" or "stopped".
    // The operation completes only after both the outcome is known and arm()
    // has finished touching it, whichever happens last. Otherwise a timer that
    // fires on another thread could free the operation while arm() still runs.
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

        enum class Outcome : std::uint8_t
        {
            Fired,
            Stopped,
        };

        TimerOperation(Executor *executor, Deadline deadline, Receiver receiver) noexcept
            : executor{executor}
            , deadline{deadline}
            , receiver{std::move(receiver)}
        {}

        Executor *executor;
        Deadline deadline;
        Receiver receiver;
        TimerId timer{};
        Outcome outcome{Outcome::Fired};
        // arm() stores armed and then loads stop_requested, while requestStop()
        // does the opposite. That only works with the default sequentially
        // consistent ordering, so do not weaken it.
        std::atomic_bool armed{false};
        std::atomic_bool stop_requested{false};
        // One share for arm() and one for the outcome.
        std::atomic_int shares{2};
        std::optional<StopCallback> on_stop;

        void start() & noexcept
        {
            executor->post([this] { arm(); });
        }

        void arm() noexcept
        {
            on_stop.emplace(stdexec::get_stop_token(stdexec::get_env(receiver)), OnStop{this});
            if (stop_requested.load())
            {
                decide(Outcome::Stopped);
                release();
                return;
            }
            const auto when = std::holds_alternative<Clock::time_point>(deadline)
                                  ? std::get<Clock::time_point>(deadline)
                                  : executor->now() + std::get<Clock::duration>(deadline);
            timer = executor->postAt(when, [this] { decide(Outcome::Fired); });
            armed.store(true);
            if (stop_requested.load() and executor->cancel(timer))
            {
                decide(Outcome::Stopped);
            }
            release();
        }

        void requestStop() noexcept
        {
            stop_requested.store(true);
            if (armed.load() and executor->cancel(timer))
            {
                // The completion must happen on the executor, as the
                // completion scheduler promises, not on the stopping thread.
                executor->post([this] { decide(Outcome::Stopped); });
            }
        }

        void decide(Outcome result) noexcept
        {
            outcome = result;
            release();
        }

        void release() noexcept
        {
            if (shares.fetch_sub(1, std::memory_order_acq_rel) != 1)
            {
                return;
            }
            on_stop.reset();
            if (outcome == Outcome::Fired)
            {
                stdexec::set_value(std::move(receiver));
            }
            else
            {
                stdexec::set_stopped(std::move(receiver));
            }
        }
    };

    struct TimerSender
    {
        using sender_concept = stdexec::sender_t;
        using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_stopped_t()>;

        Executor *executor;
        Deadline deadline;

        template <stdexec::receiver Receiver>
        TimerOperation<Receiver> connect(Receiver receiver) const noexcept
        {
            return TimerOperation<Receiver>{executor, deadline, std::move(receiver)};
        }

        Env get_env() const noexcept
        {
            return {executor};
        }
    };

    Executor *executor_;
};
} // namespace Pbox
