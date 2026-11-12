# Refactorings, Round 1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Remove the repeated stop code, the reasons that `stdexec::task` made stale, ESPHome's clashing `describe`, and the signal that reaches a half-destroyed AdminViewModel, without changing how the box behaves.

**Architecture:** A new Core header `Pbox/Core/Stops.hpp` holds the two helpers that C++26 has no name for, `ForwardStop` and `completed`. Everything else changes in place: a named concept in `Scheduler.hpp`, three checked stale reasons, an exception_ptr overload of `describeFailure` in Net, and a disconnect in `~AdminViewModel()`. There is one task per entry of `docs/superpowers/refactorings.md`, in dependency order, so the three tasks that touch `WebDavTarget::Impl::send()` follow one another.

**Tech Stack:** C++26 with GCC 16, stdexec 0.11.0-unstable-2026-11-05 (`stdexec::task`, `stopped_as_optional`), Qt 6.12, Boost.Scope, Catch2, CMake.

**Spec:** `docs/superpowers/specs/2026-11-12-refactorings-round-1-design.md`. The entries it covers are in `docs/superpowers/refactorings.md`.

## Global Constraints

- The behaviour of the box does not change, except for the AdminViewModel fix. Existing test assertions do not change.
- The standard comes first, then stdexec. Where C++26 `std::execution::task` guarantees when the frame ends, the code relies on that and the comment cites the clause. Where the standard leaves it open, stdexec's behaviour is fine, and the comment says that it is stdexec's behaviour.
- A helper exists only where C++26 has no name. Where the standard has one, such as `stdexec::stopped_as_optional`, use it.
- If a check cannot show that a reason is gone, the code stays and only its comment is corrected.
- Each task removes its own entry, or its own bullet of an entry, from `docs/superpowers/refactorings.md`.
- Refactorings found along the way go into `docs/superpowers/refactorings.md` (place, what is wrong, what would be better) and into the closing report. Do not do them here.
- Comments state intent in short real sentences and never join sentences with `;`. New public headers need Doxygen comments. Every new file starts with the three-line SPDX header. Unit tests are `<Name>.test.cpp`. Commits follow Conventional Commits and carry no Claude co-author or attribution line.
- Load the `qt-development-skills:qt-cpp-review` skill for the Qt C++ in Task 8.
- Run every build and test command inside the dev shell: `nix develop -c <command>`. Build in `build/gate`, never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Build: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target <Target>)'`. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `nix develop -c ctest --test-dir build/gate -R '^<Target>' -j 18`. Do not set the `ulimit` around `ctest`.
  - Sanitizers: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2 --target <Target>) && ctest --preset tsan -R "^<Target>" -j 18'`, and the same with `--preset asan`. Always go through the preset. Count the tests before calling a run green, because `stopOnFailure` hides the rest of a run.
  - Test targets: `CoreTests`, `SessionsTests`, `BoxTests`, `NetTests`, `WebDavTests`, `EspHomeTests`, `QtBridgeTests`. Check the exact names with `ctest --test-dir build/gate -N | grep -o '^ *Test *#[0-9]*: [A-Za-z]*' | sort -u` before the first run.

## Review Focus

1. A change to the box that is stopped while it runs: the next change is not refused as "another change is still being applied". Test in Task 4.
2. An upload that is stopped, or that fails, while the target shuts down: the caller hears of it, and nothing refers to the target afterwards. The existing WebDav tests in Task 5, run under asan and tsan.
3. A session that ends while its last piece of work still holds a stop callback on its host: the host lives until that work is gone. The existing Photobox session tests in Task 6, run under asan.
4. The admin goes away during a camera write: no C++ slot on `busyChanged` runs while it is being destroyed. Test in Task 8.
5. An ESPHome failure from Boost: the log line names the error without the Boost source line, as today. Test in Task 7.

---

### Task 1: Name the "cannot be stopped" condition in `Scheduler.hpp`

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/Scheduler.hpp` (`ScheduleOperation::start` near line 76, `ScheduleSender::get_completion_signatures` near line 101)
- Modify: `docs/superpowers/refactorings.md` (remove "`ExecutorScheduler` writes its "cannot be stopped" condition twice")

**Interfaces:**
- Produces: `template <class Env> concept CannotBeStopped = stdexec::unstoppable_token<stdexec::stop_token_of_t<Env>>;` in the detail part of `Scheduler.hpp`, next to the scheduler's own types. It takes an environment, so `start` passes `stdexec::env_of_t<Receiver>` and `get_completion_signatures` passes `ReceiverEnv`.

- [ ] **Step 1: Add the concept and use it at both places.** Give it a one-line comment that says why it is shared: the declared completions and the real ones must agree.
- [ ] **Step 2: Build and run `CoreTests`.** Expected: all pass, with the same count as before.
- [ ] **Step 3: Remove the entry from `refactorings.md` and commit.** Message: `refactor(core): name the scheduler's cannot-be-stopped condition once`.

### Task 2: One `ForwardStop` in Core

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/Stops.hpp`
- Test: `Libs/Core/Tests/Stops.test.cpp`
- Modify: `Libs/Core/CMakeLists.txt` (header and test)
- Modify: `Libs/Sessions/Source/ShotRunner.cpp` (drop the local `ForwardStop`, near line 29)
- Modify: `Libs/Core/Source/Photobox.cpp` (drop the local `ForwardStop`, near line 31)
- Modify: `Libs/Devices/WebDav/Source/WebDavTarget.cpp` (drop the local `ForwardStop`, near line 69)
- Modify: `docs/superpowers/refactorings.md` (remove "`ForwardStop` exists three times")

**Interfaces:**
- Produces, in namespace `Pbox`:

```cpp
/// Passes a stop request on to another stop source, as the callback of a stop token.
struct ForwardStop
{
    stdexec::inplace_stop_source *target;
    void operator()() const noexcept;
};
```

- [ ] **Step 1: Write the failing test** `TEST_CASE("a stop reaches the source it is forwarded to", "[stops]")`. Create `stdexec::inplace_stop_source outer, inner;` and `stdexec::inplace_stop_callback<Pbox::ForwardStop> forward{outer.get_token(), Pbox::ForwardStop{&inner}};`. `REQUIRE_FALSE(inner.stop_requested())`, call `outer.request_stop()`, then `REQUIRE(inner.stop_requested())`.
- [ ] **Step 2: Build `CoreTests`.** Expected: compile error, because `Pbox/Core/Stops.hpp` does not exist.
- [ ] **Step 3: Create `Stops.hpp` with `ForwardStop`.** Include `<stdexec/execution.hpp>`, and give the header a file comment saying that it holds the stop helpers that C++26 has no name for.
- [ ] **Step 4: Run `CoreTests`.** Expected: all pass.
- [ ] **Step 5: Replace the three local copies with `Pbox::ForwardStop`.** ShotRunner's `stdexec::stop_callback_for_t<decltype(outer), ForwardStop>` stays as written. Only the struct goes.
- [ ] **Step 6: Build and run `CoreTests`, `SessionsTests` and `WebDavTests`.** Expected: all pass.
- [ ] **Step 7: Remove the entry from `refactorings.md` and commit.** Message: `refactor(core): share ForwardStop`.

### Task 3: A stop as false, by name

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/Stops.hpp`
- Test: `Libs/Core/Tests/Stops.test.cpp`
- Modify: `Libs/Core/Source/Photobox.cpp` (`detachWhenQuiet()`, near line 401)
- Modify: `Libs/Devices/WebDav/Source/WebDavTarget.cpp` (`Impl::send()`, near line 253)
- Modify: `Libs/Box/Source/BoxController.cpp` and `Libs/Box/Include/Pbox/Box/BoxController.hpp` (remove `detach()`, near line 163, and change its two callers near lines 183 and 289)
- Modify: `docs/superpowers/refactorings.md` (remove ""A stop as false" is spelled out by hand")

**Interfaces:**
- Consumes: `Stops.hpp` from Task 2.
- Produces, in namespace `Pbox`:

```cpp
/// Completes with true once a sender without a value is done, and with false where it was stopped. A failure passes through.
template <stdexec::sender Sender>
auto completed(Sender &&sender);
```

- [ ] **Step 1: Write the failing tests** in `Stops.test.cpp`:
  - `TEST_CASE("a sender that finishes counts as completed", "[stops]")`: `REQUIRE(std::get<0>(*stdexec::sync_wait(Pbox::completed(stdexec::just()))) == true)`.
  - `TEST_CASE("a stopped sender counts as not completed", "[stops]")`: the same with `stdexec::just_stopped()`, expecting `false`.
  - `TEST_CASE("a failure passes through completed", "[stops]")`: `REQUIRE_THROWS_AS(stdexec::sync_wait(Pbox::completed(stdexec::just_error(std::make_exception_ptr(std::runtime_error{"boom"})))), std::runtime_error)`.
- [ ] **Step 2: Build `CoreTests`.** Expected: compile error, because `completed` does not exist.
- [ ] **Step 3: Implement `completed`** as `then(true) | upon_stopped(false)` over the sender, both lambdas `noexcept`.
- [ ] **Step 4: Run `CoreTests`.** Expected: all pass.
- [ ] **Step 5: Use `completed` in `Photobox::detachWhenQuiet()` and `WebDavTarget::Impl::send()`.** `SessionHost::spawn` stays as it is. It turns a value and a stop both into "not failed", which is a different idea.
- [ ] **Step 6: Remove `BoxController::detach()`.** Its two callers `co_await stdexec::stopped_as_optional(photobox_->detachDevices())` and check the optional instead of the bool. The detached `ServiceDevices` are dropped, as today.
- [ ] **Step 7: Build and run `CoreTests`, `WebDavTests` and `BoxTests`.** Expected: all pass.
- [ ] **Step 8: Remove the entry from `refactorings.md` and commit.** Message: `refactor: name a stop that counts as not done`.

### Task 4: `exclusive()` clears `busy_` with a guard, if the frame allows it

**Files:**
- Modify: `Libs/Box/Source/BoxController.cpp` (`exclusive()`, lines 132-161)
- Test: `Libs/Box/Tests/BoxController.test.cpp`
- Modify: `docs/superpowers/refactorings.md` (remove the `exclusive()` bullet of "Reasons that `stdexec::task` made stale")

**Interfaces:**
- Produces, for Tasks 5 and 6: the finding about the standard, one sentence in this task's report. It says what the current C++26 working draft (`[exec.task]`, `[task.promise]`, at https://eel.is/c++draft/exec.task) guarantees about when a task's coroutine frame is destroyed relative to the completion it reports, for a value, an error and a stop, and it cites the clause. stdexec at 2026-11-05 destroys the frame before every completion (`__completed()` and `__canceled()` in `stdexec/__detail/__task.hpp`).

- [ ] **Step 1: Read the standard's wording** and write the finding down.
- [ ] **Step 2: Write the test** `TEST_CASE("a change that is stopped while it runs leaves the box free for the next", "[box]")`. Start a change through `ControllerRig::start` that has to wait. For example, take an event change with new buzzer sessions while a session runs, which waits in `detachDevices()`. Stop it through `result.scope.request_stop()` and settle. Let the session end, so the next change does not wait for it as well. Then `REQUIRE(rig.apply(rig.controller.applyBox(rig.controller.snapshot().box)).empty())`, which is not the busy problem.
- [ ] **Step 3: Run it against today's code.** Expected: PASS. Today's code clears `busy_` on this path too. The test pins the behaviour before the change.
- [ ] **Step 4: Check on which thread a stopped change ends.** `exclusive()` starts on `options_.settings_thread`. A value and a failure come back there through the task's scheduler affinity. A stop ends the frame on the thread where it is reported. Follow each `co_await` in `applyEventNow`, `applyBoxNow`, `switchEventNow` and `createEventNow` to see whether any of them can end stopped, and where.
- [ ] **Step 5: Change the code by the result of Step 4.**
  - If every way out ends on `settings_thread`, or no change can end stopped, set `busy_` and then declare `const boost::scope::scope_exit clear_busy{[this] { busy_ = false; }};`. Drop the `try`/`catch` and the hand-written clears. The comment says why the guard is safe, with the finding from Step 1 or the stdexec behaviour it relies on.
  - Otherwise, keep the hand-written clears and rewrite the comment so it gives the true reason: a stop may end the frame on another thread, where `busy_` must not be written.
- [ ] **Step 6: Build and run `BoxTests` in gate and with `--preset tsan`.** Expected: all pass.
- [ ] **Step 7: Remove the bullet from `refactorings.md` and commit.** Message: `refactor(box): clear busy with a guard now that the frame ends in time`, or `docs(box): say why busy is cleared by hand` on the second branch.

### Task 5: WebDav's `send()` without the inner block

**Files:**
- Modify: `Libs/Devices/WebDav/Source/WebDavTarget.cpp` (`Impl::send()`, lines 230-266)
- Modify: `docs/superpowers/refactorings.md` (remove the `send()` bullet)

**Interfaces:**
- Consumes: `Pbox::ForwardStop` (Task 2), `Pbox::completed` (Task 3), the finding from Task 4 Step 1.

- [ ] **Step 1: Drop the inner block and its comment.** The stop source and both callbacks become plain locals of `send()`. They end with the frame, which ends before the caller hears of a value, an error or a stop. Cite the standard if Task 4 found a guarantee, or else stdexec's behaviour.
- [ ] **Step 2: Check whether the `finished` flag can go too.** Without the flag, a stopped `connectAndSend` reaches the caller straight from the `co_await`, and the frame, with the sockets and the open photo inside `connectAndSend`'s own frame, ends on the thread that reports the stop. Keep the flag if that thread can be anything other than the pool's, and say so in its comment. Otherwise remove the flag and `completed` here, and let the `co_await` stop the task directly. The `catch` that wraps a failure with the host and port stays in either case.
- [ ] **Step 3: Build and run `WebDavTests` in gate, `--preset asan` and `--preset tsan`.** Expected: all pass, including "a stopped upload completes at once" and "shutdown stops an upload that is still running".
- [ ] **Step 4: Remove the bullet from `refactorings.md` and commit.** Message: `refactor(webdav): let the upload's stop forwarding end with the frame`.

### Task 6: Check `SessionHost`'s retirement

**Files:**
- Modify: `Libs/Core/Source/Photobox.cpp` (`SessionHost::workDone()` near line 216, `Photobox::retireLater()` near line 617)
- Modify: `docs/superpowers/refactorings.md` (remove the `workDone()` bullet, and with it the whole "Reasons that `stdexec::task` made stale" entry, if it is now empty)

**Interfaces:**
- Consumes: the finding from Task 4 Step 1.

- [ ] **Step 1: Check what still refers to the host when `workDone()` runs.** `SessionHost::spawn` passes `stop_.get_token()` through `write_env` into the spawned work. Find out whether any operation in that chain (the task's own stop callback, `continues_on`, or the scope's spawn operation) still holds a stop callback on `stop_`, or a pointer to the host, after the last `then` returns.
- [ ] **Step 2: Change the code by the result.** If something still holds it, keep `retireLater()` and rewrite the `workDone()` comment so it names only that holder. If nothing does, retire the host at once in `workDone()`, and keep `retireLater()` only for `sessionFinished()`, whose reason ("the session may still be on the stack") is unrelated.
- [ ] **Step 3: Build and run `CoreTests` in gate, `--preset asan` and `--preset tsan`.** Expected: all pass, including "a new session can start after every way a session ends" and "shutting down stops a running session's work".
- [ ] **Step 4: Remove the bullet, or the emptied entry, from `refactorings.md` and commit.** Message: `refactor(core): retire a session host as soon as nothing refers to it`, or `docs(core): say what still holds a session host when its work is done`.

### Task 7: ESPHome uses Net's `describeFailure`

**Files:**
- Modify: `Libs/Net/Include/Pbox/Net/Failure.hpp`, `Libs/Net/Source/Failure.cpp`
- Test: `Libs/Net/Tests/Failure.test.cpp`
- Modify: `Libs/Devices/EspHome/Source/EspHomeClient.cpp` (drop the local `describe`, near line 31, and change its two callers near lines 78 and 88)
- Modify: `docs/superpowers/refactorings.md` (remove "ESPHome keeps its own `describe`")

**Interfaces:**
- Produces, in namespace `Pbox`: `std::string describeFailure(const std::exception_ptr &failure);`. It is documented like its sibling, and it calls anything that is not a `std::exception` "unknown error".

- [ ] **Step 1: Write the failing tests** in `Failure.test.cpp`:
  - `TEST_CASE("a stored failure reads like the failure itself", "[net][failure]")`: build the same refused-connection error as "a refused connection reads as such", store it with `std::make_exception_ptr`, and `REQUIRE` that `describeFailure` on the pointer equals `describeFailure` on the exception.
  - `TEST_CASE("a stored failure that is no exception is unknown", "[net][failure]")`: `REQUIRE(Pbox::describeFailure(std::make_exception_ptr(42)) == "unknown error")`.
- [ ] **Step 2: Build `NetTests`.** Expected: compile error, because there is no overload for `std::exception_ptr`.
- [ ] **Step 3: Implement the overload in `Failure.cpp`.**
- [ ] **Step 4: Run `NetTests`.** Expected: all pass.
- [ ] **Step 5: Drop ESPHome's `describe` and call `describeFailure(error)` at both places.**
- [ ] **Step 6: Build and run `EspHomeTests`.** Expected: all pass.
- [ ] **Step 7: Remove the entry from `refactorings.md` and commit.** Message: `refactor(net): describe a stored failure in Net, not in ESPHome`.

### Task 8: AdminViewModel stops forwarding the camera's writes while it goes away

**Files:**
- Modify: `Libs/QtBridge/Source/AdminViewModel.cpp` (`~AdminViewModel()`, near line 164)
- Test: `Libs/QtBridge/Tests/AdminViewModel.test.cpp`
- Modify: `docs/superpowers/refactorings.md` (remove "A guard's signal reaches a half-destroyed AdminViewModel")

**Interfaces:**
- Consumes: `ControllerRig` from `Libs/Box/Tests/FakeDevices.hpp`, and `TestCameraSettings`, whose writes answer only when the rig settles.

- [ ] **Step 1: Write the failing test** `TEST_CASE("an admin that goes away during a camera write tells no one it is busy", "[admin][camera]")`. `AdminRig` destroys the admin only after the controller shut down, and by then the write has ended. So build a `ControllerRig` and an `auto admin = std::make_unique<Pbox::Ui::AdminViewModel>(rig.controller, clock, std::chrono::minutes{5})` by hand. Settle the way `AdminRig::settle` does, unlock with an empty PIN, give the camera settings as `giveCameraSettings` in `CameraPageModel.test.cpp` does, refresh, settle, and call `camera()->apply("iso", "400")` without settling. `REQUIRE(admin->camera()->writing())`. Connect `busyChanged` to a lambda that counts calls while `bool going{false}` is true. Set `going = true`, call `admin.reset()`, and `REQUIRE(calls_while_going == 0)`. Then settle and shut the rig down.
- [ ] **Step 2: Build and run the test.** Expected: FAIL with `calls_while_going == 1`, because the write's guard calls `endWrite()` while the camera page goes away.
- [ ] **Step 3: In `~AdminViewModel()`, disconnect `CameraPageModel::writingChanged` from `AdminViewModel::busyChanged`.** Use `QObject::disconnect(&camera_, &CameraPageModel::writingChanged, this, &AdminViewModel::busyChanged)`. Its comment says that the camera page ends its open writes while it goes away, after the members declared after it are gone.
- [ ] **Step 4: Build and run `QtBridgeTests` in gate and with `--preset asan`.** Expected: all pass.
- [ ] **Step 5: Remove the entry from `refactorings.md` and commit.** Message: `fix(ui): stop forwarding camera writes while the admin goes away`.

### Task 9: Gates and closing report

**Files:**
- Modify: `docs/superpowers/refactorings.md` (only if earlier tasks left an empty heading)

- [ ] **Step 1: Run the full gates.**

```bash
nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2) && ctest --test-dir build/gate -j 18'
nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset asan -j 2) && ctest --preset asan -j 18'
nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'
nix flake check
```

Expected: all pass. Developer and the flake check have 831 tests plus the new ones, asan 823 plus them, and tsan 821 plus those that are not QML.
- [ ] **Step 2: Check that `refactorings.md` still lists "The devices repeat their scope and shutdown" and nothing this plan did.**
- [ ] **Step 3: Write the closing report.** It gives the test counts per gate, the standard's finding from Task 4, which branch Tasks 4, 5 and 6 each took and why, and any refactorings added to `refactorings.md`.
