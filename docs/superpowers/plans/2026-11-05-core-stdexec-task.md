# Core on stdexec::task Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every `exec::task` in `Libs` and `Apps` becomes the standard `stdexec::task`, with no change in behaviour.

**Architecture:** A mechanical replacement, library by library in the order they depend on each other, with the gates after each one. The default `stdexec::task<T>` with its type-erased scheduler is enough everywhere, so there is no project alias and no task environment. `exec::async_scope`, `exec::any_sender`, `exec::when_any` and `exec::asio` stay.

**Tech Stack:** C++26 with GCC 16, stdexec at `081ab7f`, Catch2, CMake, Nix.

**Spec:** `docs/superpowers/specs/2026-11-05-core-stdexec-task-design.md`. It needs `docs/superpowers/plans/2026-11-05-stdexec-vocabulary.md` done, because `stdexec::task` does not compile on the old `ExecutorScheduler`.

## Global Constraints

- No behaviour change. No coroutine is restructured, merged or split. No coroutine resumes on another thread than before.
- Existing test assertions do not change.
- Every `attempt != current_attempt_`, `context_.ended()`, `stopping_` or similar check after an await stays. A coroutine runs the code after an await even when it was stopped, as long as the awaited sender ended with a value.
- Replace `#include <exec/task.hpp>` with `#include <stdexec/execution.hpp>` where `exec::task` was the only reason for it.
- If a library's peak compile memory rises enough to endanger the 7 GB per-process limit, stop and bring it to the user.
- Unit tests are `<Name>.test.cpp`. Comments state intent in short real sentences and never join sentences with `;`. Conventional Commits with no Claude co-author or attribution line.
- Refactorings that would make the code clearly more readable, less coupled or easier to maintain, but do not fit the task, go into `docs/superpowers/refactorings.md` (place, what is wrong, what would be better). List them in the closing report. Do not do them here.
- Run every build and test command inside the dev shell: `nix develop -c <command>`.
- Build in `build/gate`, never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Build: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2)'`, adding `--target <Name>` for one target. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `nix develop -c ctest --test-dir build/gate -j 18`. Do not set the `ulimit` around `ctest`.
- Measuring compile memory for a library: touch its changed sources, then `nix develop -c sh -c '(ulimit -v 7000000; /run/current-system/sw/bin/time -v cmake --build build/gate -j 2 --target <Tests>) 2>&1 | grep "Maximum resident"'`. Do it once before the change and once after.

## Review Focus

1. An upload is cut off by the box shutting down: the socket and the open photo are closed on the pool's thread before the caller hears of it. Existing WebDav tests, run under ASan and TSan in Task 2.
2. The camera disconnects in the middle of the capture loop: the loop reconnects and keeps its thread. Existing GPhoto2 and virtual camera tests in Task 2.
3. A session ends while a photo is being kept: the write finishes, and nothing after the await touches the ended session. Existing Photobox and Sessions tests under TSan in Task 4.
4. A settings change waits for the box while it shuts down: the change completes stopped and `busy_` is cleared. Existing BoxController tests under TSan in Task 5.
5. A name lookup never answers: the timeout ends the wait and the lookup leaves the queue. Existing Net tests in Task 1.

---

### Task 1: Net

**Files:**
- Modify: `Libs/Net/Include/Pbox/Net/Resolve.hpp`, `Libs/Net/Source/Resolve.cpp`
- Test: the existing `NetTests`

**Interfaces:**
- Produces: `stdexec::task<std::vector<boost::asio::ip::tcp::endpoint>> resolveHost(boost::asio::any_io_executor, exec::async_scope &, std::string host, std::string port, std::chrono::milliseconds timeout)`. Only the return type changes.

- [ ] **Step 1: Measure compile memory for `NetTests` before the change**
- [ ] **Step 2: Replace `exec::task` with `stdexec::task` in both files**

The callers in WebDav and ESPHome still use `exec::task` until Task 2. A `stdexec::task` awaited from an `exec::task` must compile and pass. If it does not, do Task 1 and Task 2 in one commit and say so in the report.

- [ ] **Step 3: Build and run `NetTests`, `WebDavTests` and `EspHomeTests`, then measure again**

Expected: all pass, and the peak memory is close to Step 1's.

- [ ] **Step 4: Commit**

```bash
git commit -am "refactor(net): resolve names in a stdexec::task"
```

---

### Task 2: The devices

**Files:**
- Modify: `Libs/Devices/WebDav/Source/WebDavTarget.cpp`, `Libs/Devices/Download/Source/DownloadServer.cpp`, `Libs/Devices/EspHome/Source/EspHomeClient.hpp`, `Libs/Devices/EspHome/Source/EspHomeClient.cpp`, `Libs/Devices/Cups/Include/Pbox/Devices/Cups/CupsPrinter.hpp`, `Libs/Devices/Cups/Source/CupsPrinter.cpp`, `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp`, `Libs/Devices/GPhoto2/Source/GPhoto2Camera.cpp`
- Test: `WebDavTests`, `DownloadTests`, `EspHomeTests`, `CupsTests`, `GPhoto2Tests`, `GPhoto2VirtualCameraTests`

**Interfaces:**
- Consumes: `resolveHost` from Task 1.
- Produces: the private coroutines of each device as `stdexec::task`, with unchanged names and parameters.

- [ ] **Step 1: Measure compile memory for the six test targets before the change**
- [ ] **Step 2: Replace `exec::task` in the eight files, one device per commit**

The coroutines on `exec::asio::asio_thread_pool` (WebDav, Download, ESPHome) start there through `stdexec::starts_on`, as today. A probe showed the default `stdexec::task` resumes on the pool after a `use_sender` wait.

- [ ] **Step 3: For each device, build and run its tests under the developer gate, ASan and TSan, then measure**

Run for one device, for example WebDav: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target WebDavTests) && ctest --test-dir build/gate -R "^WebDavTests" -j 18'`, then the same with `--preset asan` and `--preset tsan`.
Expected: all pass, and the peak memory is close to Step 1's.

- [ ] **Step 4: Commit each device**

```bash
git commit -am "refactor(webdav): run the uploads as stdexec::task"
```

Likewise `refactor(download)`, `refactor(esphome)`, `refactor(cups)` and `refactor(gphoto2)`.

---

### Task 3: Storage

**Files:**
- Modify: `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Libs/Storage/Source/EventStorage.cpp`
- Test: `StorageTests`

**Interfaces:**
- Produces: `stdexec::task<void> runTarget(Target &)` and `stdexec::task<void> shutDownTargets()`, otherwise unchanged.

- [ ] **Step 1: Measure, replace, build and run `StorageTests` under the developer gate, ASan and TSan, measure again**

Expected: all pass, and the peak memory is close to before.

- [ ] **Step 2: Commit**

```bash
git commit -am "refactor(storage): run the upload loops as stdexec::task"
```

---

### Task 4: Core and Sessions

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/Session.hpp:62,74`, `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`
- Modify: `Libs/Sessions/Include/Pbox/Sessions/ShotRunner.hpp`, `Libs/Sessions/Source/ShotRunner.cpp`, `Libs/Sessions/Source/SingleSession.cpp`, `Libs/Sessions/Source/CollageSession.cpp`
- Modify: `Libs/Core/Tests/Photobox.test.cpp` (3 lines), and every test double that implements `SessionContext`
- Test: `CoreTests`, `SessionsTests`, `QtBridgeTests`

**Interfaces:**
- Produces, in `SessionContext`:

```cpp
virtual void run(stdexec::task<void> work) = 0;
virtual stdexec::task<EncodedImage> keep(EncodedImage image, std::string part) = 0;
```

- `Photobox::detachWhenQuiet()` becomes `stdexec::task<ServiceDevices>`.

- [ ] **Step 1: Measure, then replace in Core and Sessions together, because `Session.hpp` ties them**

`SessionHost::run` keeps `stdexec::starts_on(box_.runtime_.core, std::move(work))`, so a session's coroutine resumes on the core.

- [ ] **Step 2: Build and run `CoreTests`, `SessionsTests` and `QtBridgeTests` under the developer gate, ASan and TSan for the first two, then measure**

Expected: all pass, and the peak memory is close to before.

- [ ] **Step 3: Commit**

```bash
git commit -am "refactor(core): run sessions and the box's waits as stdexec::task"
```

---

### Task 5: Box, and the closing gates

**Files:**
- Modify: `Libs/Box/Include/Pbox/Box/BoxController.hpp`, `Libs/Box/Source/BoxController.cpp`, `Libs/Box/Include/Pbox/Box/Devices.hpp`, `Libs/Box/Source/Devices.cpp`
- Test: `BoxTests`, then everything

**Interfaces:**
- Produces: `stdexec::task<void> shutDownDevices(BuiltDevices)` and the controller's private coroutines as `stdexec::task`, with unchanged names. `ApplySender` still wraps them through `exec::async_scope::nest`.

- [ ] **Step 1: Measure, replace, build and run `BoxTests` under the developer gate, ASan and TSan, measure again**

- [ ] **Step 2: Check that nothing uses `exec::task` any more**

Run: `grep -rnP '(?<!std)exec::task|exec/task\.hpp' Libs Apps --include='*.hpp' --include='*.cpp'` (a plain grep for `exec::task` also matches `stdexec::task`)
Expected: no output.

- [ ] **Step 3: Run all gates**

```bash
nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2) && ctest --test-dir build/gate -j 18'
nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset asan -j 2) && ctest --preset asan -j 18'
nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'
nix flake check --option cores 6 --max-jobs 1 -L
```

Expected: all pass.

- [ ] **Step 4: Commit**

```bash
git commit -am "refactor(box): run the settings changes as stdexec::task"
```

- [ ] **Step 5: Closing report**

Gates with test counts, the compile memory per library before and after, and the entries added to `docs/superpowers/refactorings.md`.
