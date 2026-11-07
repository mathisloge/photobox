// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <cstddef>
#include <utility>
#include <stdexec/execution.hpp>
#include "GuiDispatcher.hpp"

namespace Pbox::Ui
{
namespace Detail
{
/// The part of GuiTasks that its hops reach. Only the GUI thread reads and writes `closed`. The dispatcher is safe from
/// any thread.
struct GuiQueue
{
    GuiQueue() = default;
    GuiQueue(const GuiQueue &) = delete;
    GuiQueue &operator=(const GuiQueue &) = delete;
    GuiQueue(GuiQueue &&) = delete;
    GuiQueue &operator=(GuiQueue &&) = delete;
    ~GuiQueue() = default;

    /// The hops are posted to this object, so a GuiTasks can deliver its own and no one else's.
    QObject receiver;
    GuiDispatcher dispatcher{&receiver};
    /// Set while the GuiTasks goes away. A hop that arrives then ends its flow without running its next step.
    bool closed{false};
};
} // namespace Detail

/**
 * Hops onto the GUI thread of a GuiTasks.
 *
 * A hop always arrives on the GUI thread. It completes stopped once its
 * GuiTasks is closed, so a flow's next step never runs while its model goes
 * away. That is why it can complete stopped, and why stdexec::task refuses it
 * for its own way back: a flow must come back through GuiTasks::answer().
 */
class GuiScheduler
{
    struct Env
    {
        Detail::GuiQueue *queue;

        template <class Cpo>
        GuiScheduler query(stdexec::get_completion_scheduler_t<Cpo> /*unused*/) const noexcept
        {
            return GuiScheduler{*queue};
        }
    };

    template <class Receiver>
    struct Operation
    {
        using operation_state_concept = stdexec::operation_state_t;

        Operation(Detail::GuiQueue *queue, Receiver receiver)
            : queue{queue}
            , receiver{std::move(receiver)}
        {}
        // The posted hop points at this operation, so it must stay where it was started.
        Operation(const Operation &) = delete;
        Operation &operator=(const Operation &) = delete;
        Operation(Operation &&) = delete;
        Operation &operator=(Operation &&) = delete;
        ~Operation() = default;

        Detail::GuiQueue *queue;
        Receiver receiver;

        void start() & noexcept
        {
            queue->dispatcher.post([this] { arrive(); });
        }

        void arrive() noexcept
        {
            if (queue->closed)
            {
                stdexec::set_stopped(std::move(receiver));
            }
            else
            {
                stdexec::set_value(std::move(receiver));
            }
        }
    };

    struct Sender
    {
        using sender_concept = stdexec::sender_t;
        using completion_signatures = stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_stopped_t()>;

        Detail::GuiQueue *queue;

        template <stdexec::receiver Receiver>
        Operation<Receiver> connect(Receiver receiver) const
        {
            return Operation<Receiver>{queue, std::move(receiver)};
        }

        Env get_env() const noexcept
        {
            return {queue};
        }
    };

  public:
    using scheduler_concept = stdexec::scheduler_t;

    /// A scheduler for the GUI thread that owns the queue.
    explicit GuiScheduler(Detail::GuiQueue &queue) noexcept
        : queue_{&queue}
    {}

    /// A sender that completes on the GUI thread, or stopped once the queue is closed.
    Sender schedule() const noexcept
    {
        return {queue_};
    }

    /// Two schedulers are the same when they hop onto the same queue.
    bool operator==(const GuiScheduler &) const noexcept = default;

  private:
    Detail::GuiQueue *queue_;
};

/// The environment of a GuiTask: it starts and resumes on the GUI thread.
struct GuiTaskEnv
{
    using start_scheduler_type = GuiScheduler;
};

/// A coroutine that runs a model's flow on the GUI thread. Start it with GuiTasks::run().
template <class T = void>
using GuiTask = stdexec::task<T, GuiTaskEnv>;

namespace Detail
{
/**
 * A sender that already comes back on the GUI thread.
 *
 * stdexec::task adds a hop of its own after every await unless the sender
 * says it is already back, and that hop would need a scheduler that cannot
 * fail. This one says so through affine(), the member stdexec's affine
 * algorithm looks for. C++26 lets only the standard library's own senders
 * answer that member and wants a domain for others (P3941R4), and P4151
 * renames the algorithm. A stdexec update that follows the standard more
 * closely may need this changed.
 */
template <class Inner>
struct GuiAnswer
{
    using sender_concept = stdexec::sender_t;

    Inner inner;

    template <class Self, class... Env>
    static consteval auto get_completion_signatures()
    {
        return stdexec::get_completion_signatures<Inner, Env...>();
    }

    template <stdexec::receiver Receiver>
    auto connect(Receiver receiver) &&
    {
        return stdexec::connect(std::move(inner), std::move(receiver));
    }

    Inner affine() &&
    {
        return std::move(inner);
    }
};
} // namespace Detail

/**
 * Runs a model's flows as coroutines on the GUI thread.
 *
 * Every flow ends on the GUI thread, so nothing here needs a lock. A flow
 * comes back from another thread only through answer(). The destructor
 * closes the model, stops its flows and delivers its own remaining hops
 * until none is left, so it never waits on the event loop. Declare it as the
 * last member of its model, so it goes first and every other member still
 * exists while the last hops arrive.
 *
 * @code
 * GuiTask<void> AdminBoxModel::askForQueues()
 * {
 *     std::vector<PrinterQueue> queues;
 *     {
 *         // Reset as soon as the answer is in, before it is handed on, also on a stop.
 *         const boost::scope::scope_exit answered{[this] { queues_asked_ = false; }};
 *         queues = co_await tasks_.answer(requests_.printerQueues());
 *     }
 *     setQueues(std::move(queues));
 * }
 * @endcode
 */
class GuiTasks
{
  public:
    /// Construct it on the GUI thread, because its hops are delivered on the thread that made it.
    GuiTasks() = default;
    GuiTasks(const GuiTasks &) = delete;
    GuiTasks &operator=(const GuiTasks &) = delete;
    GuiTasks(GuiTasks &&) = delete;
    GuiTasks &operator=(GuiTasks &&) = delete;
    /**
     * Closes, stops every flow and delivers this model's own remaining hops.
     *
     * Call it on the GUI thread, and never from inside one of this model's own flows, which it would wait for forever.
     */
    ~GuiTasks();

    /**
     * Starts a flow on the GUI thread, right here.
     *
     * The flow's first step runs before this returns, so a sender it starts
     * is started at the same moment as before. A failure that escapes the
     * flow is logged.
     *
     * @param task The flow, a member function of the model that returns a GuiTask.
     */
    void run(GuiTask<void> task);

    /**
     * The completion of a sender from another thread, back on the GUI thread.
     *
     * A closed model gets no answer: the flow then ends without its next step.
     *
     * @param sender What the flow waits for, such as a request to the controller.
     * @return A sender with the same completions, which a GuiTask can await.
     */
    template <stdexec::sender Sender>
    auto answer(Sender &&sender)
    {
        auto inner = stdexec::continues_on(std::forward<Sender>(sender), GuiScheduler{queue_});
        return Detail::GuiAnswer<decltype(inner)>{std::move(inner)};
    }

  private:
    Detail::GuiQueue queue_;
    // Only the GUI thread counts, because every flow starts and ends there.
    std::size_t running_{0};
    stdexec::counting_scope scope_;
};
} // namespace Pbox::Ui
