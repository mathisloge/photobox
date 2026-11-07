# The core on stdexec::task

## Intent

The project should use one coroutine type, and that type should be the standard one. `stdexec::task` is stdexec's implementation of C++26 `std::execution::task` ([P3552R3](https://wg21.link/p3552r3)), while `exec::task` is an extension. The user decided to move the whole core now, instead of piloting `stdexec::task` in the GUI first.

This is the third of four steps:

1. Update stdexec to `081ab7fc36eacc603806f188fa2a013d992947f6`, the first commit of [the vocabulary step](2026-11-04-stdexec-vocabulary-design.md).
2. [The vocabulary](2026-11-04-stdexec-vocabulary-design.md), which also prepares `ExecutorScheduler`.
3. This step.
4. [The GUI tasks](2026-11-04-gui-tasks-design.md).

## Goals

- Every `exec::task` in `Libs` and `Apps` becomes `stdexec::task`.
- No change in behaviour.

## Non-goals

- `exec::async_scope` stays. Moving to `counting_scope` and `spawn` is a topic of its own.
- No coroutine is restructured, merged or split. Readability changes belong to the vocabulary step or to [the list of later refactorings](#while-building).
- `exec::any_sender`, `exec::when_any` and `exec::asio` stay, because the standard has nothing for them.

## Anti-goals

The move has failed, even if the tests pass, if behaviour changes, if a coroutine resumes on another thread than before, or if the build no longer fits the memory limit in the project rules.

## Constraints

Throwaway probes at stdexec `081ab7f` showed:

- The default `stdexec::task<T>`, with its type-erased `task_scheduler`, works on every scheduler the core starts coroutines on: the patched `ExecutorScheduler` with its timer, and `exec::asio::asio_thread_pool` with an asio wait through `use_sender`. Nested tasks and tasks spawned into `exec::async_scope` with `upon_error` work too. So the core needs no task environment of its own.
- With the `ExecutorScheduler` of today it does not compile (`_THE_START_SCHEDULER_IN_THE_ENVIRONMENT_IS_INCOMPATIBLE_WITH_THE_TASK_START_SCHEDULER_`). The vocabulary step's change to it is a precondition.
- `co_await` on an `any_sender` works directly at this commit. At the old pin it did not compile.
- Both task types behave the same where the probes looked: after a stop, the code after an await still runs when the awaited sender ended with a value, and a stopped sender ends the coroutine without resuming it. Every check such as `attempt != current_attempt_` or `context_.ended()` therefore stays.
- The project uses nothing only `exec::task` has, such as `at_coroutine_exit` or `reschedule_coroutine_on`.
- The probes did not cover entering a task after a stop. `exec::task` skipped a task awaited once a stop was requested, `stdexec::task` starts it. The final review found this. The camera loop checks for the stop itself now, because it makes device calls between its awaits. Elsewhere the new behaviour is kept: it lets `BoxController` clear `busy_` and lets a session finish keeping a photo.
- `stdexec::task` destroys a stopped coroutine's frame before it reports the stop, where `exec::task` destroyed it later. Comments that relied on the old order were corrected or noted in `docs/superpowers/refactorings.md`.
- What it costs to compile `stdexec::task` was not measured. The project's builds run at `-j 2` with a per-process memory limit, because larger ones were killed.

The size: about 70 lines in 23 files under `Libs`, and 3 in `Libs/Core/Tests/Photobox.test.cpp`. The interface `SessionContext` in `Libs/Core/Include/Pbox/Core/Session.hpp` changes its types for `run()` and `keep()`.

## Approaches

There is one sensible way: replace the type file by file, in the order the libraries depend on each other, with the gates after each library. A project alias such as `Pbox::Task` was considered and left out, because it would only hide the standard name and does not cover a difference in behaviour.

## Design

Order of the commits, each with green gates:

1. `Libs/Net` (`resolveHost`).
2. The devices: WebDav, Download, ESPHome, CUPS, GPhoto2.
3. `Libs/Storage`.
4. `Libs/Core` and `Libs/Sessions` together, because `Session.hpp` ties them.
5. `Libs/Box`.

After each step, compare the build's peak memory with the step before. If it rises enough to endanger the limit, stop and bring it to the user.

## Testing

No assertion changes, because a changed assertion would mean changed behaviour. The existing tests cover every coroutine, the camera loop, the uploads, the HTTP exchanges and the shutdowns included. Gates as in the project rules: developer preset, ASan and TSan, and the flake check once at the end.

## While building

The user asked to note refactorings that would make the code clearly more readable, less coupled or easier to maintain, but that do not fit the current task. They go into `docs/superpowers/refactorings.md`, one entry each with the place, what is wrong and what would be better, and are listed in the step's closing report. Do not do them in this step.

## Calls made in this design

The user decided to move the whole core now, as the third step. Not yet ruled on by the user: the order of the commits, leaving out a `Pbox::Task` alias, the stop on rising build memory, and the file for later refactorings.

## Left to the builder

Includes, and whether a library's tests move in the same commit as its code.
