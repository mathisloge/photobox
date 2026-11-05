# stdexec Vocabulary Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Move stdexec to `081ab7fc36eacc603806f188fa2a013d992947f6`, give each repeated async piece one name, make the worker steps read as "do this on the workers", and prepare `ExecutorScheduler` for `stdexec::task`.

**Architecture:** The new names live in `Libs/Core`, next to `DeviceSenders.hpp`, so every library that already uses Core gets them. Each replacement is mechanical and keeps behaviour. The one new behaviour is in `ExecutorScheduler`, which declares a stop only where its receiver can be stopped, as stdexec's `run_loop` does.

**Tech Stack:** C++26 with GCC 16, stdexec, Qt 6.12, Catch2, CMake, Nix.

**Spec:** `docs/superpowers/specs/2026-11-04-stdexec-vocabulary-design.md`. Steps 3 and 4 are `docs/superpowers/plans/2026-11-05-core-stdexec-task.md` and `docs/superpowers/plans/2026-11-05-gui-tasks.md`.

## Global Constraints

- No behaviour change, except `ExecutorScheduler`'s completions in an environment that cannot be stopped.
- Existing test assertions do not change.
- `stdexec::` pieces first, `exec::` only after checking, and the standard wherever possible. `exec::any_sender` and `exec::when_any` stay.
- Unit tests are `<Name>.test.cpp`. A comment or test name does not mention a plan or task number.
- Comments state intent in short real sentences and never join sentences with `;`. New public headers need Doxygen comments, because Doxygen warnings fail the flake check.
- Every new file starts with the project's three-line SPDX header.
- Conventional Commits with no Claude co-author or attribution line.
- Refactorings that would make the code clearly more readable, less coupled or easier to maintain, but do not fit the task, go into `docs/superpowers/refactorings.md` (place, what is wrong, what would be better). List them in the closing report. Do not do them here.
- Run every build and test command inside the dev shell: `nix develop -c <command>`. The shell provides stdexec, so a gate configured outside it finds the wrong one.
- Build in `build/gate`, never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Configure: `nix develop -c cmake --preset developer -B build/gate -DQT_QML_GENERATE_QMLLS_INI=OFF`
  - Build: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2)'`, adding `--target <Name>` for one target. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `nix develop -c ctest --test-dir build/gate -j 18`. Do not set the `ulimit` around `ctest`.

## Review Focus

1. A photo is taken while the box shuts down: decoding still turns a broken JPEG into the failure text guests see, and a stop stays a stop, never an empty preview. Test in Task 4.
2. A worker function throws something that is not a `std::exception`: `offload` still completes with a text ("unknown error"), and nothing terminates. Test in Task 3.
3. A storage write is cut short by a stop after `never_stopped` was replaced: a photo being kept must still be finished. The existing EventStorage and Photobox tests cover it; Task 2 runs them under ASan and TSan.
4. `ExecutorScheduler` is used by `exec::task` after the change: a stop request still ends a waiting `schedule` with `set_stopped`. Test in Task 5.
5. WebDav, the download server and ESPHome after the stdexec update, because `use_sender` changed: their existing tests must pass under ASan and TSan. Task 1.

---

### Task 1: Update stdexec

**Files:**
- Modify: `Nix/stdexec.nix:39-47`

**Interfaces:**
- Produces: stdexec at `081ab7fc36eacc603806f188fa2a013d992947f6` for every later task.

- [ ] **Step 1: Point the package at the new commit**

In `Nix/stdexec.nix` set `version = "0.11.0-unstable-2026-11-05";`, `rev = "081ab7fc36eacc603806f188fa2a013d992947f6";` and `hash = "sha256-Zl6qMs2fOYc+SLkbYQgkCYmKgxAmDCkDj8bYw5vDTZY=";`. The hash is the NAR hash of the unpacked GitHub tarball. If Nix reports a mismatch, use the hash it reports. `rapids-cmake` stays at `v24.02.00`, because the new `cmake/RAPIDS.cmake` still defaults to `24.02`.

- [ ] **Step 2: Build the package**

Run: `nix build .#stdexec -L`
Expected: success. `result/include/exec/asio/asio_config.hpp` exists, because the build generates it from `asio_config.hpp.in`.

- [ ] **Step 3: Reconfigure the gate on the new stdexec**

Run: `nix develop -c cmake --preset developer -B build/gate --fresh -DQT_QML_GENERATE_QMLLS_INI=OFF && grep '^stdexec_DIR' build/gate/CMakeCache.txt`
Expected: the path contains `stdexec-0.11.0-unstable-2026-11-05`.

- [ ] **Step 4: Run the developer gate**

Run: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2)' && nix develop -c ctest --test-dir build/gate -j 18`
Expected: all pass. A compile error from the new stdexec is fixed in the code that uses it, with the smallest change that keeps behaviour.

- [ ] **Step 5: Run ASan and TSan**

Run: `nix develop -c sh -c 'cmake --preset asan --fresh && (ulimit -v 7000000; cmake --build --preset asan -j 2) && ctest --preset asan -j 18'`
Then: `nix develop -c sh -c 'cmake --preset tsan --fresh && (ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'`
Expected: all pass. WebDav, Download and ESPHome are the ones to watch, because `exec::asio::use_sender` changed.

- [ ] **Step 6: Commit**

```bash
git add Nix/stdexec.nix
git commit -m "build(nix): update stdexec to 081ab7f"
```

Tell the user that `build/developer` needs `cmake --preset developer --fresh` inside the dev shell before VS Code builds there again.

---

### Task 2: One name for senders and for "never stop"

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/DeviceSenders.hpp`
- Modify: `Libs/Core/Include/Pbox/Core/Camera.hpp:24-25`, `CameraSettings.hpp:46-56`, `Photobox.hpp:78-82`, `Printer.hpp:49`, `StorageTarget.hpp:24-28`
- Modify: `Libs/Box/Include/Pbox/Box/BoxController.hpp` (`ApplySender`), `Libs/Box/Include/Pbox/Box/AdminRequests.hpp:26-31`, `Libs/Box/Tests/AdminRequests.test.cpp:97`
- Modify: the `never_stop_token` sites in `Libs/Storage/Source/EventStorage.cpp`, `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp:127`, `Libs/Devices/Cups/Source/CupsPrinter.cpp`, `Libs/Devices/WebDav/Source/WebDavTarget.cpp`, `Libs/Devices/EspHome/Source/EspHomeClient.cpp`, `Libs/Devices/Download/Source/DownloadServer.cpp`, `Libs/Core/Source/Photobox.cpp`, `Libs/Devices/GPhoto2/Source/GPhoto2Camera.cpp`, `Libs/Box/Source/BoxController.cpp`
- Test: `Libs/Core/Tests/DeviceSenders.test.cpp`, `Libs/Core/CMakeLists.txt`

**Interfaces:**
- Produces, in `Pbox/Core/DeviceSenders.hpp`:

```cpp
/// A type-erased sender with one value, a failure as std::exception_ptr, and a stop the caller can request.
template <class... Values>
using ResultSender = exec::any_sender<exec::any_receiver<
    stdexec::completion_signatures<stdexec::set_value_t(Values...), stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>,
    StopQuery>>;
```

- `ApplySender = ResultSender<std::vector<SettingsProblem>>`, `DetachSender = ResultSender<ServiceDevices>`, `UploadSender = ResultSender<>`, `PrintSender = ResultSender<>`, `CaptureSender = ResultSender<EncodedImage>`, `SettingsSender = ResultSender<std::vector<CameraSetting>>`, `DoneSender = ResultSender<>`. `RequestSender` goes, and `AdminRequests.hpp` uses `ResultSender` directly. `CaptureCompletions` and `PrintCompletions` stay, because the hand-written senders use them. `ShutdownSender` and `KeepSender` keep their own form.

- [ ] **Step 1: Write the test that pins the alias**

`DeviceSenders.test.cpp`, case "a ResultSender carries a value, a failure and a stop": `STATIC_REQUIRE` that `ResultSender<int>`'s completion signatures are exactly `set_value_t(int)`, `set_error_t(std::exception_ptr)` and `set_stopped_t()`, and that `ResultSender<>` has `set_value_t()`. Add the file to `CoreTests`.

- [ ] **Step 2: Run it to make sure it fails**

Run: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target CoreTests)'`
Expected: FAIL, `ResultSender` is not declared.

- [ ] **Step 3: Add `ResultSender` and replace the spelled-out forms**

Each alias in Interfaces keeps its name and its doc comment, so callers do not change.

- [ ] **Step 4: Replace every "never stop" with `stdexec::unstoppable`**

`stdexec::write_env(x, stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}})` becomes `stdexec::unstoppable(x)`. Try the same for `EventStorage::never_stopped_` and the local `never_stopped` in `SessionHost::keep`. Keep the `inplace_stop_source` where `unstoppable` does not compile around a type-erased sender, or where a test fails, and say so in the closing report. Keep each site's comment that says why it must not be stopped.

- [ ] **Step 5: Run the developer gate, then ASan and TSan**

Commands as in Global Constraints, with `asan` and `tsan` presets.
Expected: all pass, the new case included.

- [ ] **Step 6: Commit**

```bash
git add Libs
git commit -m "refactor(core): name the type-erased sender and the senders that must not stop"
```

---

### Task 3: `describe` and `offload` in Core

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/Describe.hpp`, `Libs/Core/Include/Pbox/Core/Offload.hpp`
- Test: `Libs/Core/Tests/Describe.test.cpp`, `Libs/Core/Tests/Offload.test.cpp`
- Modify: `Libs/Core/CMakeLists.txt`
- Modify: `Libs/Core/Source/Photobox.cpp:21-35`, `Libs/Storage/Source/EventStorage.cpp:25-39`, `Libs/Devices/GPhoto2/Source/GPhoto2Camera.cpp:22-36`, `Libs/Box/Source/BoxController.cpp` (`describeError`), `Libs/Sessions/CMakeLists.txt:22`
- Delete: `Libs/Sessions/Source/Describe.hpp`

**Interfaces:**
- Produces:

```cpp
namespace Pbox
{
/// The message of an exception for the log, or "unknown error" for anything that is no std::exception.
std::string describe(const std::exception_ptr &error);   // inline in Describe.hpp

/// Runs the function on the scheduler. A throw becomes its describe() text. A stop stays a stop.
template <stdexec::scheduler Scheduler, std::invocable Function>
auto offload(Scheduler scheduler, Function function);
}
```

- `offload` completes with `set_value_t(std::expected<std::invoke_result_t<Function>, std::string>)` and `set_stopped_t()`, never with an error. A `void` result is not supported. Build it from `stdexec::schedule(scheduler) | stdexec::then(...)` with a `noexcept` lambda, so it works with `exec::task` and `stdexec::task`.
- `EspHomeClient.cpp`'s own `describe` stays, because it answers with `describeFailure`.

- [ ] **Step 1: Write the failing tests**

`Describe.test.cpp`:
- "describe gives an exception's message": `describe(std::make_exception_ptr(std::runtime_error{"boom"})) == "boom"`.
- "describe calls anything else an unknown error": `describe(std::make_exception_ptr(42)) == "unknown error"`.

`Offload.test.cpp`, on a `Pbox::AsioExecutor executor{"test-work"}`:
- "offload hands back the value": `sync_wait(offload(ExecutorScheduler{executor}, [] { return 7; }))` gives a value equal to `7`, and the function ran on another thread than the test's.
- "offload turns a throw into text": a function throwing `std::runtime_error{"broken"}` gives `std::unexpected("broken")`.
- "offload calls an unknown throw an unknown error": a function throwing `42` gives `std::unexpected("unknown error")`.
- "a stopped offload stays stopped": wrapped in `stdexec::write_env(..., stdexec::prop{stdexec::get_stop_token, source.get_token()})` with `source.request_stop()` before, `sync_wait` returns an empty optional and the function did not run.

- [ ] **Step 2: Run them to make sure they fail**

Run: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target CoreTests)'`
Expected: FAIL, `Pbox/Core/Describe.hpp` not found.

- [ ] **Step 3: Implement both headers and replace the copies**

The copies in `Photobox.cpp`, `EventStorage.cpp`, `GPhoto2Camera.cpp` and `BoxController.cpp`, and `Sessions/Source/Describe.hpp`, go. Their users include `<Pbox/Core/Describe.hpp>`.

- [ ] **Step 4: Run the developer gate**

Expected: all pass, the six new cases included.

- [ ] **Step 5: Commit**

```bash
git add Libs/Core Libs/Storage Libs/Devices/GPhoto2 Libs/Box Libs/Sessions
git commit -m "refactor(core): describe a failure in one place and add offload for worker steps"
```

---

### Task 4: The worker steps and `ShotRunner::attempt()`

**Files:**
- Modify: `Libs/Sessions/Source/ShotRunner.cpp:181-267`, `Libs/Sessions/Include/Pbox/Sessions/ShotRunner.hpp`
- Modify: `Libs/Sessions/Source/CollageSession.cpp:169-203`
- Modify: `Libs/Devices/GPhoto2/Source/GPhoto2Camera.cpp:460-507` (`previewOnce`)
- Test: `Libs/Sessions/Tests/CollageSession.test.cpp`, `Libs/Sessions/Tests/Presenter.test.cpp` and `Libs/Core/Tests/Photobox.test.cpp`, which run `ShotRunner` through the single and the collage session, and `Libs/Devices/GPhoto2/Tests/GPhoto2Camera.test.cpp`

**Interfaces:**
- Consumes: `offload` and `describe` from Task 3.
- Produces, file-local in `ShotRunner.cpp`:

```cpp
// The preview and, for a collage, the slot's photo, both decoded from the camera's JPEG.
DecodedShot decodeShot(const EncodedImage &original, std::optional<Size> slot, Size preview_size);
// The camera's photo, or why there is none: a failure, a stop by the camera, or no answer in time.
auto photoOrReason(Camera &camera, ExecutorScheduler core, std::chrono::milliseconds timeout);
```

- `photoOrReason` returns the sender `exec::when_any(from_camera, timeout)` builds today, with the same texts: "the camera stopped the capture", "the camera did not answer in time", and `describe(error)` for a failure. A throwing `camera.capture()` stays handled in `attempt()`, as today.
- In `CollageSession.cpp` the render becomes a file-local `RenderedCollage renderShots(const CollageTemplate &, std::vector<SlotPhoto>, Size preview_size)` behind `offload`. In `GPhoto2Camera.cpp` the decode becomes a private `std::optional<PooledFrame> decodePreview(const EncodedImage &)` behind `offload`, which keeps both debug log lines.

- [ ] **Step 1: Pin the failure text of a broken photo**

No test today feeds the camera a photo that does not decode. Add "a photo that cannot be decoded fails the shot" to `CollageSession.test.cpp`: the test camera delivers bytes that are no JPEG, and the session ends the way a failed capture ends it, with the box back at idle. It must pass before the change, so it pins today's behaviour.

- [ ] **Step 2: Replace the three worker steps with `offload` and the named functions**

Captures stay explicit, so `slot_` is copied on the core and not read on a worker. Every `attempt != current_attempt_` and `context_.ended()` check stays where it is, because a coroutine runs the code after an await even when it was stopped.

- [ ] **Step 3: Move `from_camera` and `timeout` into `photoOrReason`**

`attempt()` then reads: check, ask, check, decode, check, report.

- [ ] **Step 4: Run the developer gate, then ASan and TSan for `SessionsTests`, `CoreTests` and `GPhoto2Tests`**

Expected: all pass with unchanged assertions.

- [ ] **Step 5: Commit**

```bash
git commit -am "refactor(sessions): name the worker steps and the camera's answer"
```

---

### Task 5: `ExecutorScheduler` for `stdexec::task`, and the closing gates

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/Scheduler.hpp:88-105` (`ScheduleSender`), `:65-86` (`ScheduleOperation::start`)
- Test: `Libs/Core/Tests/Scheduler.test.cpp`

**Interfaces:**
- Produces: `ExecutorScheduler::schedule()` completes with `set_value_t()` only when the receiver's stop token is an `unstoppable_token`, and with `set_value_t()` and `set_stopped_t()` otherwise. `stdexec::task` needs this, and step 3 relies on it.

```cpp
template <class, class ReceiverEnv>
static consteval auto get_completion_signatures() noexcept;   // replaces the fixed completion_signatures
```

- `ScheduleOperation::start` uses `if constexpr` on the same condition, so it never names `set_stopped` for a receiver that cannot take it. `TimerSender` does not change.

- [ ] **Step 1: Write the failing tests**

In `Scheduler.test.cpp`:
- "a stdexec::task resumes on the ExecutorScheduler": on an `AsioExecutor`, `sync_wait(stdexec::starts_on(scheduler, task()))`, where `task()` is a `stdexec::task<std::thread::id>` that awaits `scheduler.schedule_after(5ms)` and returns `std::this_thread::get_id()`. The id is the executor's thread, taken from `sync_wait(scheduler.schedule() | then(get_id))` before.
- "schedule under an unstoppable token can only complete with a value": `STATIC_REQUIRE` that the completions of `stdexec::unstoppable(scheduler.schedule())` are exactly `set_value_t()`.
- "a stop still ends a waiting schedule": `schedule()` under a stop source with `request_stop()` before it starts completes stopped. This pins exec::task's behaviour.

- [ ] **Step 2: Run them to make sure they fail**

Run: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target CoreTests)'`
Expected: FAIL to compile, `_THE_START_SCHEDULER_IN_THE_ENVIRONMENT_IS_INCOMPATIBLE_WITH_THE_TASK_START_SCHEDULER_`.

- [ ] **Step 3: Make the completions depend on the receiver's environment**

The pattern is stdexec's own `run_loop` scheduler in `stdexec/__detail/__run_loop.hpp`.

- [ ] **Step 4: Run all gates**

```bash
nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2) && ctest --test-dir build/gate -j 18'
nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset asan -j 2) && ctest --preset asan -j 18'
nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'
nix flake check --option cores 6 --max-jobs 1 -L
```

Expected: all pass. The flake check also builds `apiDocs`, where Doxygen fails on a warning in the new headers.

- [ ] **Step 5: Commit**

```bash
git commit -am "feat(core): let ExecutorScheduler serve stdexec::task"
```

- [ ] **Step 6: Closing report**

Gates with test counts, any `never_stopped` that had to stay, and the entries added to `docs/superpowers/refactorings.md`.
