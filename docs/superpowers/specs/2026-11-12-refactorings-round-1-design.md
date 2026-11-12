# Refactorings, round 1

The first round through `docs/superpowers/refactorings.md`. It covers the small stdexec helpers, the reasons that `stdexec::task` made stale, and two standalone fixes.

## Why

These entries were noted during the stdexec cleanup and left out on purpose. Each one is small. Together they remove repeated code, comments whose reason no longer holds, a name clash that is one include away, and a signal that reaches a half-destroyed object. The behaviour of the box stays the same, apart from the AdminViewModel fix.

## Goals

- `Scheduler.hpp` states its "cannot be stopped" condition once, as a named concept that `ScheduleOperation::start` and `ScheduleSender::get_completion_signatures` both use.
- One `ForwardStop` in a Core header replaces the copies in `ShotRunner.cpp`, `Photobox.cpp` and `WebDavTarget.cpp`.
- One helper, for example `completed(sender)`, turns a value-less sender's stop into `false` and its value into `true`. It replaces the hand-written `then(true) | upon_stopped(false)` in `Photobox::detachWhenQuiet()` and `WebDavTarget::Impl::send()`. `BoxController::detach()` goes, and its callers use `stdexec::stopped_as_optional` on `detachDevices()`, because that sender has a value.
- The three stale reasons are checked against how the frame ends today, and each place is simplified where the reason is gone:
  - `BoxController::exclusive()` clears `busy_` with a `boost::scope::scope_exit`, if the check confirms that the frame always ends on the core thread. The builder decides.
  - In `WebDavTarget::Impl::send()`, the inner block goes, and the `finished` flag probably goes too. With the stdexec of 2026-11-05, the frame is destroyed before the caller hears of a value, an error or a stop. So the stop source and its callbacks already end in time.
  - `Photobox::SessionHost::workDone()` and `retireLater()` keep retiring later if the scope's own operation still holds a stop callback on the host, which is likely. In that case only the comment changes, so it names only that reason.
- ESPHome's file-local `describe(const std::exception_ptr &)` becomes a public overload `describeFailure(const std::exception_ptr &)` in Net. It wraps the existing `describeFailure(const std::exception &)`. ESPHome calls the overload, and the clash with `Pbox::describe` from `Pbox/Core/Describe.hpp` is gone.
- `~AdminViewModel()` disconnects the forward from `CameraPageModel::writingChanged` to `AdminViewModel::busyChanged` before its members go away. `CameraPageModel` does not change.
- Each finished entry is removed from `refactorings.md`.

## Non-goals

- The shared scope-and-shutdown class for the devices. It comes in a later round.
- Splitting `Photobox`.
- Replacing WebDav's stop forwarding with `stdexec::counting_scope` and `associate`. The entry names this as a possibility, but it is a larger change than sharing `ForwardStop`.
- Any other item from the open list in the memory notes.

## Anti-goals

- A helper for its looks only. `ForwardStop` and `completed` exist because C++26 has no name for them. Where the standard has a name, such as `stopped_as_optional`, the code uses it.
- A simplification that only seems to work. If a check cannot show that a reason is gone, the code stays as it is, and only the comment is corrected.

## Constraints

- The standard comes first, then stdexec (the user's rule, 2026-11-12). Where C++26 `std::execution::task` guarantees when the frame ends, the code relies on that and the comment cites it. Where the standard leaves it open, relying on stdexec's behaviour is fine, and the comment says that this is stdexec's behaviour, so a later stdexec update can be checked against it.
- The comment style from the memory notes applies: say the intent in short, real sentences, write no `;` joins, and use Doxygen on the new header.
- Refactorings found along the way go into `refactorings.md`. They are not done in this round.
- Gates follow the build-memory rules: run them in `build/gate` at `-j 2`, and run sanitizer runs through `--preset asan` or `--preset tsan`.

## Approaches

1. **One plan, one task per entry, in dependency order.** Chosen. The Core helpers go first. Then the call sites move onto them, then the stale reasons are checked, with WebDav last because by then it already uses the helpers. ESPHome and AdminViewModel come at the end. Each task is one commit, and the full gates run once. This is small enough for one plan, and the order keeps the three tasks that touch `send()` from conflicting.
2. **One plan per group.** Each group could stop on its own. Not chosen: it runs the gates three times for little work, and two of the plans would both edit `send()`.
3. **One plan, tasks cut by file.** Each file is touched once. Not chosen: each commit would mix several ideas, which makes the history and the review harder.

## Tests

- **AdminViewModel:** a new test connects a C++ slot to `busyChanged` and destroys the model while a camera write is open. It fails under ASan before the fix and passes after it.
- **`exclusive()`:** if the `scope_exit` change is made, a test stops a change while it runs and checks that the next change is not refused as busy. Today only "a shutdown while a change waits" exists.
- **WebDav and Photobox:** the existing stop and shutdown tests must pass under tsan and asan.
- **Everything else** keeps its behaviour, and the existing tests cover it.
- **Final gates:** developer, asan, tsan and the flake check. Before calling a sanitizer run green, count its tests, because `stopOnFailure` hides the rest of a run.

## Left to the builder

- The name and place of the Core header, for example `Pbox/Core/Stops.hpp`, and the exact name of `completed`.
- What C++26 `[exec.task]` says about when the frame is destroyed, read in the current working draft. The comments follow from that, by the rule above.
- Whether the `finished` flag in `send()` can go together with the block. A stop can then reach the caller straight from the `co_await`. The builder must check on which thread the sockets and the open photo are then closed.
