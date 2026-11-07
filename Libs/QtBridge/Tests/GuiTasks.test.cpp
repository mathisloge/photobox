// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QMetaObject>
#include <QObject>
#include <atomic>
#include <chrono>
#include <functional>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/DeviceSenders.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <Pbox/Ui/GuiTasks.hpp>
#include <boost/scope/scope_exit.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

using namespace std::chrono_literals;
using Pbox::Ui::GuiTask;
using Pbox::Ui::GuiTasks;

namespace
{
// Delivers the GUI thread's events until the condition holds, as the event loop would.
void pumpUntil(const std::function<bool()> &done)
{
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (not done() and std::chrono::steady_clock::now() < end)
    {
        QCoreApplication::processEvents();
        std::this_thread::sleep_for(1ms);
    }
}

// Work on another thread, the way a model asks the controller or the camera.
struct Worker
{
    Pbox::AsioExecutor executor{"test-work"};

    Pbox::ExecutorScheduler scheduler()
    {
        return Pbox::ExecutorScheduler{executor};
    }
};

GuiTask<void> firstStep(GuiTasks &tasks, Worker &worker, bool &started, std::thread::id &resumed_on)
{
    started = true;
    co_await tasks.answer(stdexec::schedule(worker.scheduler()));
    resumed_on = std::this_thread::get_id();
}

GuiTask<void> catchesFailure(GuiTasks &tasks, Worker &worker, std::thread::id &caught_on)
{
    try
    {
        co_await tasks.answer(stdexec::schedule(worker.scheduler()) |
                              stdexec::then([] { throw std::runtime_error{"the camera refused"}; }));
    }
    catch (const std::exception &)
    {
        caught_on = std::this_thread::get_id();
    }
}

GuiTask<void> loopOverAnswers(GuiTasks &tasks, Worker &worker, std::vector<std::thread::id> &steps)
{
    for (int i = 0; i < 5; ++i)
    {
        co_await tasks.answer(stdexec::schedule(worker.scheduler()));
        steps.push_back(std::this_thread::get_id());
    }
}

GuiTask<int> innerFlow(GuiTasks &tasks, Worker &worker)
{
    co_await tasks.answer(stdexec::schedule(worker.scheduler()));
    co_return 5;
}

GuiTask<void> outerFlow(GuiTasks &tasks, Worker &worker, int &result)
{
    result = co_await innerFlow(tasks, worker);
}

// Answers the way BoxController does: a stdexec::task on another thread, nested in a scope and type-erased.
struct ControllerLike
{
    Pbox::ExecutorScheduler settings_thread;
    exec::async_scope scope;

    stdexec::task<std::vector<int>> applyNow(int value)
    {
        co_await settings_thread.schedule_after(1ms);
        co_return std::vector{value};
    }

    stdexec::task<std::vector<int>> failNow()
    {
        co_await settings_thread.schedule_after(1ms);
        throw std::runtime_error{"the change failed"};
    }

    Pbox::ResultSender<std::vector<int>> apply(int value)
    {
        return scope.nest(stdexec::starts_on(settings_thread, applyNow(value)));
    }

    Pbox::ResultSender<std::vector<int>> fail()
    {
        return scope.nest(stdexec::starts_on(settings_thread, failNow()));
    }
};

GuiTask<void> boxThenEvent(GuiTasks &tasks, ControllerLike &controller, std::vector<int> &out, bool &caught)
{
    auto problems = co_await tasks.answer(controller.apply(1));
    auto more = co_await tasks.answer(controller.apply(2));
    problems.insert(problems.end(), more.begin(), more.end());
    try
    {
        co_await tasks.answer(controller.fail());
    }
    catch (const std::exception &)
    {
        caught = true;
    }
    out = std::move(problems);
}

GuiTask<void> touchesTheModelAfterwards(GuiTasks &tasks,
                                        Worker &worker,
                                        std::chrono::milliseconds work,
                                        std::atomic_bool &worked,
                                        int &after,
                                        std::atomic_bool *begun = nullptr)
{
    co_await tasks.answer(stdexec::schedule(worker.scheduler()) | stdexec::then([work, &worked, begun] {
                              if (begun != nullptr)
                              {
                                  *begun = true;
                              }
                              std::this_thread::sleep_for(work);
                              worked = true;
                          }));
    ++after;
}

GuiTask<void> waitsLong(GuiTasks &tasks, Worker &worker, bool &after)
{
    co_await tasks.answer(worker.scheduler().schedule_after(1h));
    after = true;
}

enum class Ending
{
    Value,
    Failure,
    Stop,
};

GuiTask<void> guarded(GuiTasks &tasks, Worker &worker, Ending ending, std::thread::id &guard_ran_on)
{
    const boost::scope::scope_exit guard{[&guard_ran_on] { guard_ran_on = std::this_thread::get_id(); }};
    co_await tasks.answer(stdexec::schedule(worker.scheduler()) | stdexec::then([ending] {
                              if (ending == Ending::Failure)
                              {
                                  throw std::runtime_error{"broken"};
                              }
                              if (ending == Ending::Stop)
                              {
                                  // Long enough that the model goes away first.
                                  std::this_thread::sleep_for(50ms);
                              }
                          }));
}

// Whether a GuiTask can await the sender. A sender from another thread may only come back through answer().
template <class Sender>
concept AwaitableInGuiTask = requires(GuiTask<void>::promise_type &promise, Sender sender) {
    promise.await_transform(std::move(sender)).await_ready();
};
} // namespace

TEST_CASE("a sender from another thread is only awaited through answer", "[ui][tasks]")
{
    Worker worker;
    GuiTasks tasks;
    using Direct = decltype(stdexec::schedule(worker.scheduler()));
    using Answered = decltype(tasks.answer(stdexec::schedule(worker.scheduler())));
    STATIC_REQUIRE_FALSE(AwaitableInGuiTask<Direct>);
    // The mistake a model would really make: awaiting a request from the controller without answer().
    STATIC_REQUIRE_FALSE(AwaitableInGuiTask<Pbox::ResultSender<int>>);
    STATIC_REQUIRE(AwaitableInGuiTask<Answered>);
}

TEST_CASE("the first step runs before run returns", "[ui][tasks]")
{
    Worker worker;
    bool started{false};
    std::thread::id resumed_on;
    GuiTasks tasks;
    tasks.run(firstStep(tasks, worker, started, resumed_on));
    REQUIRE(started);
    pumpUntil([&] { return resumed_on != std::thread::id{}; });
}

TEST_CASE("a flow comes back on the GUI thread", "[ui][tasks]")
{
    Worker worker;
    bool started{false};
    std::thread::id resumed_on;
    GuiTasks tasks;
    tasks.run(firstStep(tasks, worker, started, resumed_on));
    pumpUntil([&] { return resumed_on != std::thread::id{}; });
    REQUIRE(resumed_on == std::this_thread::get_id());
}

TEST_CASE("a flow catches a failure on the GUI thread", "[ui][tasks]")
{
    Worker worker;
    std::thread::id caught_on;
    GuiTasks tasks;
    tasks.run(catchesFailure(tasks, worker, caught_on));
    pumpUntil([&] { return caught_on != std::thread::id{}; });
    REQUIRE(caught_on == std::this_thread::get_id());
}

TEST_CASE("a loop over answers stays on the GUI thread", "[ui][tasks]")
{
    Worker worker;
    std::vector<std::thread::id> steps;
    GuiTasks tasks;
    tasks.run(loopOverAnswers(tasks, worker, steps));
    pumpUntil([&] { return steps.size() == 5; });
    REQUIRE(steps == std::vector<std::thread::id>(5, std::this_thread::get_id()));
}

TEST_CASE("a flow awaits another flow", "[ui][tasks]")
{
    Worker worker;
    int result{0};
    GuiTasks tasks;
    tasks.run(outerFlow(tasks, worker, result));
    pumpUntil([&] { return result != 0; });
    REQUIRE(result == 5);
}

TEST_CASE("a flow awaits a task behind an any_sender", "[ui][tasks]")
{
    Worker settings;
    ControllerLike controller{settings.scheduler(), {}};
    std::vector<int> out;
    bool caught{false};
    {
        GuiTasks tasks;
        tasks.run(boxThenEvent(tasks, controller, out, caught));
        pumpUntil([&] { return caught; });
    }
    REQUIRE(out == std::vector{1, 2});
    REQUIRE(caught);
    controller.scope.request_stop();
    stdexec::sync_wait(controller.scope.on_empty());
}

TEST_CASE("the destructor returns with an answer queued and no event loop", "[ui][tasks]")
{
    Worker worker;
    std::atomic_bool worked{false};
    int after{0};
    {
        GuiTasks tasks;
        tasks.run(touchesTheModelAfterwards(tasks, worker, 0ms, worked, after));
        while (not worked)
        {
            std::this_thread::sleep_for(1ms);
        }
        // Long enough for the worker to queue the hop. Nothing delivers it, because nothing pumps.
        std::this_thread::sleep_for(50ms);
    }
    REQUIRE(after == 0);
    QCoreApplication::processEvents();
    REQUIRE(after == 0);
}

TEST_CASE("the destructor returns when the answer comes during its wait", "[ui][tasks]")
{
    Worker worker;
    std::atomic_bool begun{false};
    std::atomic_bool worked{false};
    int after{0};
    {
        GuiTasks tasks;
        tasks.run(touchesTheModelAfterwards(tasks, worker, 100ms, worked, after, &begun));
        // The stop only reaches work that has not begun, so this waits until the work runs and cannot be stopped.
        while (not begun)
        {
            std::this_thread::sleep_for(1ms);
        }
    }
    REQUIRE(worked);
    REQUIRE(after == 0);
}

TEST_CASE("the destructor stops a flow's long work", "[ui][tasks]")
{
    Worker worker;
    bool after{false};
    const auto start = std::chrono::steady_clock::now();
    {
        GuiTasks tasks;
        tasks.run(waitsLong(tasks, worker, after));
    }
    // The stop reaches the timer on the other thread, so nothing waits for the hour.
    REQUIRE(std::chrono::steady_clock::now() - start < 2s);
    REQUIRE_FALSE(after);
}

TEST_CASE("a guard runs on a value, a failure and a stop, on the GUI thread", "[ui][tasks]")
{
    Worker worker;
    const auto gui = std::this_thread::get_id();
    for (const auto ending : {Ending::Value, Ending::Failure, Ending::Stop})
    {
        std::thread::id guard_ran_on;
        {
            GuiTasks tasks;
            tasks.run(guarded(tasks, worker, ending, guard_ran_on));
            if (ending != Ending::Stop)
            {
                pumpUntil([&] { return guard_ran_on != std::thread::id{}; });
            }
        }
        REQUIRE(guard_ran_on == gui);
    }
}

TEST_CASE("the destructor delivers only its own hops", "[ui][tasks]")
{
    Worker worker;
    std::atomic_bool worked{false};
    int after{0};
    QObject other;
    bool other_ran{false};
    {
        GuiTasks tasks;
        tasks.run(touchesTheModelAfterwards(tasks, worker, 10ms, worked, after));
        QMetaObject::invokeMethod(&other, [&other_ran] { other_ran = true; }, Qt::QueuedConnection);
    }
    REQUIRE_FALSE(other_ran);
    QCoreApplication::processEvents();
    REQUIRE(other_ran);
}

TEST_CASE("answers and the destructor in any order", "[ui][tasks]")
{
    Worker worker;
    std::mt19937 random{42};
    // Wide enough that some rounds see the answer arrive, also on a busy machine under a sanitizer.
    std::uniform_int_distribution<int> pause{0, 1000};
    int resumed{0};
    int stopped{0};
    for (int round = 0; round < 2000; ++round)
    {
        std::atomic_bool worked{false};
        int after{0};
        {
            GuiTasks tasks;
            tasks.run(touchesTheModelAfterwards(tasks, worker, 0ms, worked, after));
            const auto end = std::chrono::steady_clock::now() + std::chrono::microseconds{pause(random)};
            while (std::chrono::steady_clock::now() < end)
            {
                QCoreApplication::processEvents();
            }
        }
        QCoreApplication::processEvents();
        REQUIRE(after <= 1);
        (after == 1 ? resumed : stopped) += 1;
    }
    // Both ways out must have happened, or the test did not test the race.
    REQUIRE(resumed > 0);
    REQUIRE(stopped > 0);
}
