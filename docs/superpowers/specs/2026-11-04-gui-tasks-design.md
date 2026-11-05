# Coroutines on the GUI thread

## Intent

The admin models start work on other threads and handle the answer through `spawnOnGui`, with one lambda for the value and one for a failure or a stop. A flow with more than one step becomes a chain or a callback that calls itself. `BoxThenEvent` in `AdminViewModel::apply()` and `CameraPageModel::applyNext()` are the worst cases: the user has to read them several times to understand them.

The user's measure: code must be understood on first reading, and it must be readable, safe and pleasant to read. A model's flow should read from top to bottom, as one function, on the GUI thread.

The user also wants `stdexec::task` considered from the start, because that is what the standard is moving to. The core moves to it in the step before this one, so the whole project then uses one coroutine type.

This is the last of four steps:

1. Update stdexec to `081ab7fc36eacc603806f188fa2a013d992947f6`, the first commit of [the vocabulary step](2026-11-04-stdexec-vocabulary-design.md).
2. [The vocabulary](2026-11-04-stdexec-vocabulary-design.md), which also prepares `ExecutorScheduler`.
3. [The core on `stdexec::task`](2026-11-05-core-stdexec-task-design.md).
4. [The GUI tasks](2026-11-04-gui-tasks-design.md).


The rule for every choice below comes from the user: use what stdexec offers as `stdexec::`, the parts of C++26 `std::execution`, first. Look at the `exec::` extensions only after that, and follow the standard wherever possible.

This is built after [the vocabulary step](2026-11-04-stdexec-vocabulary-design.md) has landed. It uses its names, such as `ResultSender` for the senders it awaits and `describe` for the log line of a failed flow.

## Goals

- Every `spawnOnGui` call becomes a coroutine member function of its model.
- `spawnOnGui` and `Ended` are gone.
- A model's blocking `sync_wait` in its destructor is gone, without a deadlock at shutdown.
- A coroutine never runs model code after its model began to go away.
- Forgetting the way back to the GUI thread does not compile.

## Non-goals

- Moving the core to `stdexec::task`. That is [step 3](2026-11-05-core-stdexec-task-design.md), done before this one.
- `LiveViewBridge`, `GuestViewModel` and the observers in `AdminViewModel`. Other threads push events into them and nobody waits for an answer, so there is no flow to write down. They keep `GuiDispatcher`.
- A general Qt scheduler for other code.

## Anti-goals

The work has failed, even if it compiles and the tests pass, if:

- guests or the admin can see any change in behaviour while the box runs
- QML has to change, because a Q_PROPERTY or Q_INVOKABLE changed
- `main.cpp` or a shutdown order has to change
- the app can hang when it closes

## Constraints

What the code has to live with. All of it was found while exploring.

- **`exec::task` and `stdexec::task` both resume after a stop.** When the awaited sender ends with a value, the code after the await runs, even if a stop was requested. `exec::task` keeps its scheduler type-erased without a stop query (`exec/task.hpp`, `__any_scheduler_impl_t`), so its way back never sees the token. Only a plain sender chain ends at the `continues_on`.
- **The GUI thread is blocked at shutdown.** `QCoreApplication::exec()` has returned and the destructors run. A hop waiting in Qt's queue is never delivered, so a blocking wait for it hangs. A first spike that relied on the stop token did hang.
- **Late answers must not reach the model.** `QQmlApplicationEngine` is destroyed before the models and owns `CollagePreviewProvider`, so `CollageEditorModel::previews_` dangles by then. An answer that ran the model's code during destruction could also call a device that was shut down.
- **`stdexec::task` demands a way back that cannot fail.** Its automatic hop is `unstoppable(schedule(...))`, and it refuses a scheduler whose `schedule` can complete stopped. At the old pin `362cdc7` it also could not await an `any_sender` directly (`has no member named 'query'`). At `081ab7f`, which this work moves to first, that compiles and runs.
- **Member order.** `scope_` is the last member of each model today, so it goes first. The new member keeps that place.
- **C++26 wants the way back to be infallible.** [P3941R4](https://wg21.link/p3941r4), approved for C++26, requires the scheduler of the way back to be infallible and the coroutine to be resumed there even when the work was stopped. Only senders of the standard library may customise this through a member `sndr.affine_on()`. Other senders do it through a domain (P3826). [P4151](https://wg21.link/p4151r1) renames the algorithm.
- **Cleanup on a stop is RAII.** [P3552R3](https://wg21.link/p3552r3) treats a stop like an exception that cannot be caught: the coroutine is never resumed, and its frame is destroyed, which runs the destructors of its locals. Asynchronous cleanup is left out of the task on purpose. The papers for it, P2849 and P1662, are still open. C++26 has no scope guard: P0052 went into the Library Fundamentals TS v3 only.
- **Qt's queue is invisible to ThreadSanitizer.** That is why `GuiDispatcher` has its `Envelope`, and `CMake/tsan.supp` covers the rest.

## Approaches

Three ways were considered, and each was run as a throwaway spike or reasoned through against the code.

- **1. Everything ends on the GUI thread. Chosen by the user.** A model's destructor delivers its own remaining hops. Each hop looks at a flag when it arrives, and a closed model's coroutine ends stopped without running its next step. There are no locks, no list of waiting hops and no completion from another thread. The price is a short sleep in a destructor while work is still running, and one documented departure from C++26 (see [The departure from the standard](#the-departure-from-the-standard)).
- **2. Models shut down like devices.** Each model gets a `shutdown()`, and `main` keeps delivering events until it completes. It matches the devices and is the one way that follows C++26 to the letter, with an infallible scheduler. But late answers run model code after a stop, so every flow must stay harmless then, and `main` and all test rigs change. The user chose 1 now and keeps this one open for later (see [Later: approach 2](#later-approach-2)).
- **3. Close by hand, with a list of waiting hops.** It works and has no sleep, but needs a lock, and coroutines may end on other threads. ThreadSanitizer found a real lifetime bug in the spike of this one.

A stop-driven hop was tried first and hung, for the reason in Constraints.

## Design

### The pieces

```cpp
class GuiTasks
{
  public:
    ~GuiTasks();                      // closes, stops, delivers its own hops until nothing runs
    void run(GuiTask<void> task);     // starts here, so the first step runs before this returns
    auto answer(auto &&sender);       // the sender's completion, back on this thread
};
```

`GuiTask<T>` is `stdexec::task<T, GuiTaskEnv>`, where the environment names the GUI scheduler as `start_scheduler_type`. Each model that has flows replaces `dispatcher_` and `scope_` with one `GuiTasks tasks_` as its last member. A model that also takes pushed events keeps `dispatcher_` for those, which is `AdminViewModel` only.

### How it works

Everything on this side happens on the GUI thread, including the end of every coroutine. That is why it needs no lock.

- `run()` counts the task and spawns it into a `stdexec::counting_scope` with `stdexec::spawn`, with the GUI scheduler as its start scheduler, written into the environment. It starts inline, so a sender is created at the same moment as today and the order of calls does not change. A failure is logged with `describe`, and the count goes down on the GUI thread when the task ends.
- `answer(sender)` is `continues_on(sender, gui)`, wrapped in a small sender with an `affine()` member. That member tells `stdexec::task` the sender already comes back on its thread, so it adds no hop of its own. Every awaited `any_sender` goes through it as well, because the GUI scheduler is not infallible.
- The GUI scheduler's `schedule` posts through a `GuiDispatcher` onto a private `QObject` of `GuiTasks`. When the hop arrives, it completes stopped if the model is closed, and with a value otherwise. Because it can complete stopped, `stdexec::task` refuses it for its automatic hop. A `co_await` without `answer` therefore does not compile, which is wanted.
- The destructor:

```cpp
GuiTasks::~GuiTasks()
{
    closed_ = true;
    scope_.request_stop();
    // Only this model's own hops are delivered, so nothing else runs while the model goes away.
    while (running_ > 0)
    {
        QCoreApplication::sendPostedEvents(&receiver_, QEvent::MetaCall);
        if (running_ > 0)
        {
            std::this_thread::sleep_for(1ms);
        }
    }
    // A counting_scope must be joined before it goes. Nothing runs any more, so this returns at once.
    stdexec::sync_wait(scope_.join());
}
```

The spike in the appendix still uses `exec::async_scope`. `counting_scope` and `spawn` are the C++26 pieces for the same job, so they replace it.

### What a stop means

A stop ends a coroutine without running its next step. `try/catch` does not see it. Today the stop branches reset flags such as `setBusy(false)`, `queues_asked_ = false` and `endWrite()`. These resets stay, written the standard way for a stop: as a local whose destructor runs on every way out. C++26 has no scope guard, so it is `boost::scope::scope_exit`, which has the same shape as the TS's `std::experimental::scope_exit`:

```cpp
GuiTask<void> AdminBoxModel::askForQueues()
{
    // Whatever the answer, the next refresh may ask again.
    const boost::scope::scope_exit done{[this] { queues_asked_ = false; }};
    try
    {
        setQueues(co_await tasks_.answer(requests_.printerQueues()));
    }
    catch (...)
    {
        printer_problem_ = tr("Die Drucker konnten nicht gelesen werden");
        Q_EMIT printersChanged();
    }
}
```

This is safe here, where the project avoids such guards elsewhere: a frame ends on the GUI thread in every case, and the spike checked that a local's destructor runs there on a stop.

Two things to watch:

- **Order.** The guard runs last. Where the code resets a flag first today, as `refreshPrinters` does before `setQueues`, check each case, and reset first by hand where the order matters.
- **The closed model.** A guard also runs while the model goes away. There it may only reset the model's own flags. A signal such as the one in `setBusy(false)` then reaches nobody, which is fine. A guard must not call a device or anything the model does not own.

### How a caller reads

```cpp
GuiTask<void> AdminViewModel::applyBoxThenEvent(BoxSettings box, std::optional<EventSettings> event, BrokenFile broken)
{
    auto problems = co_await tasks_.answer(controller_.applyBox(std::move(box), broken));
    if (not refused(problems) and event.has_value())
    {
        problems = co_await tasks_.answer(controller_.applyEvent(std::move(*event), broken));
    }
    finished(Change::BoxThenEvent, std::move(problems));
}
```

A failure is a `try/catch` around the awaits, and `finished` gets "the change failed, see the log", as today. `refused()` is today's check for a problem in `kBoxFile`. The comment that explains why a saved box also reports the old event's problems moves with it.

The refusal rule stays in `AdminViewModel`. A flow with several awaits now returns to the GUI thread between them, where today it continues on the settings thread. Nothing else runs in that gap that could interfere, because `busy()` keeps other changes out.

`CameraPageModel::applyNext()` becomes a loop over the values:

```cpp
for (auto &[id, value] : back)
{
    try
    {
        co_await tasks_.answer(camera_->applySetting(std::move(id), std::move(value)));
    }
    catch (...)
    {
        failed = true;
    }
}
```

### Rules for writing a flow

- A flow is a member function, never a lambda coroutine, because a lambda's captures do not live in the frame.
- Its parameters are taken by value, so the frame owns them.
- State set before the flow starts, such as `setBusy(true)`, stays before `tasks_.run(...)`.
- Cleanup that must happen on every way out, including a stop, is a `boost::scope::scope_exit` at the top of the flow.
- Code after a `co_await` only sets the model's own state, and starts new work only through senders that complete stopped once the box has shut down. It does not use what others own, such as `previews_`, without checking that it is still there. This costs nothing now and keeps [approach 2](#later-approach-2) a small step.
- `answer` is the one way back, also where the task's own hop would do. Then there is exactly one place where the behaviour changes later.

### Callers

All ten move, in `AdminViewModel` (`importFile`, `run`), `AdminBoxModel` (`refreshPrinters`, `refreshPaper`), `CameraPageModel` (`readSettings`, `apply`, `focusNow`, `applyNext`) and `CollageEditorModel` (`templateSlots`, `previewCollage`). A flow that re-reads, such as `read_again_` in `CameraPageModel::readSettings`, may become a loop where that reads better.

### What stays

`GuiDispatcher` keeps `post` and loses `spawnOnGui` and `Ended`. `GuiTasks` uses it, so the ThreadSanitizer handling stays in one place.

## The departure from the standard

Approach 1 departs from C++26 in two places, both inside `GuiTasks`:

- The GUI scheduler ends a hop stopped once the model is closed, so it is not infallible. That is what keeps model code from running while the model goes away. The standard wants the coroutine resumed after a stop, and has no piece for "no more model code from here on".
- `answer` marks its sender as already back on the GUI thread through stdexec's member `affine()`. The standard reserves that member for its own senders and wants a domain for others. Use the domain if the pinned stdexec supports it for user senders. Otherwise keep `affine()`, with a comment that names P3941 and P4151.

Everything else uses the standard pieces: `stdexec::task`, `counting_scope`, `spawn`, `continues_on`, `unstoppable` and `stopped_as_optional`. `exec::any_sender` stays, because the standard has no type-erased sender.

## Known risks

- **`.affine()` may not be stable API.** stdexec reads it in `__affine.hpp`, and the code is pinned to an unstable revision. A stdexec update that follows the standard more closely could break it, and `GuiAnswer` is the one place to fix.
- **`counting_scope` on the GUI thread is untested.** An earlier probe used it with `associate` on worker threads, but the GUI spike used `exec::async_scope`. Step 1 proves it.
- **`stdexec::task` is new in the project.** Step 3 brings it to the core first, so its surprises show there.
- **A task behind an `any_sender`.** This is what `BoxController` returns, an `exec::task` today and a `stdexec::task` after step 3. A spike proved it at both pins: a `stdexec::task` on the GUI thread awaited an `exec::task` that `exec::async_scope::nest` and `starts_on` an `ExecutorScheduler` had wrapped into an `any_sender`, twice in a row and once with a failure. Step 1 proves it again in the project.
  If it fails there, adapt the sender inside `GuiAnswer` first, where the fix stays local. Otherwise stop and bring it to the user.

## Steps

Each step leaves all gates green.

1. **`GuiTasks`.** Port it from [the appendix](#appendix-the-spikes-pieces) and add `GuiTasks.test.cpp`, used by nothing yet. Include a flow that awaits an `exec::task` behind an `any_sender` on a real thread, as `BoxController` returns it.
2. **`AdminBoxModel` and `CollageEditorModel`.** The simple single-await flows first.
3. **`CameraPageModel`.** This includes the loop in `applyNext`.
4. **`AdminViewModel`.** This includes `BoxThenEvent`.
5. **Remove `spawnOnGui` and `Ended`,** and the includes that are left over.

## Testing

Existing assertions stay, because a changed assertion would mean changed behaviour. New direct tests in `GuiTasks.test.cpp`. Each was a check in the throwaway spike, which passed them all with no ThreadSanitizer, AddressSanitizer or UndefinedBehaviorSanitizer report:

- The first step runs before `run()` returns.
- A flow resumes on the GUI thread after an await, also for a nested `any_sender`, after a failure caught with `try/catch`, and across a loop of awaits.
- The destructor returns with a hop queued and no event loop, and no model code runs afterwards.
- The destructor returns when the work ends during its wait.
- A coroutine stopped during the wait ends on the GUI thread.
- A `boost::scope::scope_exit` in a flow runs on a value, on a failure and on a stop, on the GUI thread.
- The destructor delivers only its own hops, and another object's event still runs later.
- A stress case of random timing between answers and the destructor, under ThreadSanitizer and AddressSanitizer.

Whether a flow that forgets `answer` is refused can be pinned with a `requires` check if that proves practical.

Gates at the end of each step: developer preset, ASan, and TSan for the QtBridge tests. The QML suites run in the developer preset and stay out of TSan. Run the flake check once at the end. Load `qt-cpp-review` for the Qt C++ here.

## While building

The user asked to note refactorings that would make the code clearly more readable, less coupled or easier to maintain, but that do not fit the current task. They go into `docs/superpowers/refactorings.md`, one entry each with the place, what is wrong and what would be better, and are listed in the step's closing report. Do not do them in this step.

## Calls made in this design

The user decided:

- Approach 1, with the departure from C++26 documented, and approach 2 kept open for later.
- `stdexec::task` for the whole project: the core in step 3, the GUI here.
- `GuiDispatcher` stays for pushed events.
- The stop branches' flag resets stay, as `boost::scope::scope_exit`.
- `stdexec::` pieces first, `exec::` only after checking, the standard wherever possible.
- The two writing rules that prepare approach 2.
- The whole core moves to `stdexec::task` first, in step 3, which also settles the user's wish to weigh that move if the task behind an `any_sender` fails.
- stdexec moves to `081ab7f` before this work, as the vocabulary step's first commit.

These were decided while writing this up, and the user has not ruled on them:

- The names `GuiTasks`, `GuiTask`, `answer` and `refused`.
- The refusal rule stays in `AdminViewModel`, not in `BoxController`.
- The order of the steps.

## Left to the builder

- File layout, and whether the scheduler and the wrapper sender are private to `GuiTasks`.
- How a failed read is told apart from a failed model step in a flow, as long as the texts shown stay the same.
- Whether `sleep_for` becomes a wait that an arriving hop ends, if that stays as short.

## Later: approach 2

Approach 2 follows C++26 to the letter. After this work, moving to it takes:

- **`GuiTasks`:** the scheduler becomes infallible and the closed check goes. One file.
- **`answer`:** it stays and passes the sender through, so no flow changes. Forgetting it is then no fault, because the task's own hop is right.
- **`main.cpp` and the test rigs:** a step that delivers the last answers while the engine, the models and the devices still live. The hard part is that the controller's answers only come once the box has shut down, so the GUI thread must deliver events while the box shuts down.
- **Each flow:** check that it stays harmless when it runs on after a stop. The writing rules above keep this check small.
- **What stays:** the `scope_exit` guards and `counting_scope`.

## Later

- If `GuiTasks` then moves to a scheduler that cannot fail, the closed check needs another home.

## Appendix: the spike's pieces

The throwaway spike that proved this design, against Qt 6.12 and both stdexec pins, `362cdc7` and `081ab7f`. It is a starting point, not finished code: it logs with `puts`, has no Doxygen, and puts everything in one file. Its tests ran with a real `QCoreApplication` and `exec::single_thread_context` as the worker.

```cpp
// Everything on this side happens on the Qt thread, including the end of every coroutine, so nothing needs a lock.
struct GuiQueue
{
    QObject receiver;
    bool closed{false};

    void post(std::move_only_function<void()> hop)
    {
        // Qt's queue orders this where ThreadSanitizer cannot see it, so the atomic shows the order.
        struct Envelope
        {
            std::move_only_function<void()> hop;
            std::atomic_bool sealed{false};
        };
        auto envelope = std::make_unique<Envelope>();
        envelope->hop = std::move(hop);
        envelope->sealed.store(true, std::memory_order_release);
        QMetaObject::invokeMethod(
            &receiver,
            [envelope = std::move(envelope)] {
                if (envelope->sealed.load(std::memory_order_acquire))
                {
                    envelope->hop();
                }
            },
            Qt::QueuedConnection);
    }
};

class GuiScheduler
{
  public:
    using scheduler_concept = stdexec::scheduler_t;

    explicit GuiScheduler(GuiQueue *queue) noexcept
        : queue_{queue}
    {}

    bool operator==(const GuiScheduler &) const noexcept = default;

  private:
    struct Env
    {
        GuiQueue *queue;

        template <class Cpo>
        GuiScheduler query(stdexec::get_completion_scheduler_t<Cpo> /*unused*/) const noexcept
        {
            return GuiScheduler{queue};
        }
    };

    template <class Receiver>
    struct Operation
    {
        using operation_state_concept = stdexec::operation_state_t;

        GuiQueue *queue;
        Receiver receiver;

        void start() & noexcept
        {
            queue->post([this] { arrive(); });
        }

        // A closed model takes no more answers, so its coroutine ends here without running its next step.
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

        GuiQueue *queue;

        template <stdexec::receiver Receiver>
        Operation<Receiver> connect(Receiver receiver) const
        {
            return {queue, std::move(receiver)};
        }

        Env get_env() const noexcept
        {
            return {queue};
        }
    };

  public:
    Sender schedule() const noexcept
    {
        return {queue_};
    }

  private:
    GuiQueue *queue_;
};

struct GuiTaskEnv
{
    using start_scheduler_type = GuiScheduler;
};

template <class T = void>
using GuiTask = stdexec::task<T, GuiTaskEnv>;

// Tells stdexec::task that this sender already comes back on its thread, so it adds no hop of its own.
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

// What a model owns to run coroutines on its thread.
class GuiTasks
{
  public:
    GuiTasks() = default;
    GuiTasks(const GuiTasks &) = delete;
    GuiTasks &operator=(const GuiTasks &) = delete;

    ~GuiTasks()
    {
        queue_.closed = true;
        scope_.request_stop();
        // Only this model's own hops are delivered, so nothing else runs while the model goes away.
        while (running_ > 0)
        {
            QCoreApplication::sendPostedEvents(&queue_.receiver, QEvent::MetaCall);
            if (running_ > 0)
            {
                std::this_thread::sleep_for(1ms);
            }
        }
    }

    // Started right here, so the first step runs before this returns. Only the steps after an await hop.
    void run(GuiTask<void> task)
    {
        ++running_;
        scope_.spawn(stdexec::write_env(std::move(task), stdexec::prop{stdexec::get_start_scheduler, GuiScheduler{&queue_}}) |
                     stdexec::upon_error([](std::exception_ptr) noexcept { std::puts("task ended with an error"); }) |
                     stdexec::upon_stopped([]() noexcept {}) | stdexec::then([this]() noexcept { --running_; }));
    }

    // The answer of another thread, back on this one. A closed model gets none.
    template <class Sender>
    auto answer(Sender &&sender)
    {
        auto inner = stdexec::continues_on(std::forward<Sender>(sender), GuiScheduler{&queue_});
        return GuiAnswer<decltype(inner)>{std::move(inner)};
    }

  private:
    GuiQueue queue_;
    std::size_t running_{0};
    exec::async_scope scope_;
};
```
