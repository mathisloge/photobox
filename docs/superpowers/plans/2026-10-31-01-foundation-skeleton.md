# Foundation and Walking Skeleton Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the new layered tree next to the old code and prove it end to end: a fake camera feeds a Qt-free core, which runs a single-photo session (countdown, capture, preview) that a minimal QML screen shows.

**Architecture:** Qt-free libraries live under `Libs/`, executables under `Apps/`. The core runs on one executor thread and uses stdexec senders through one concrete scheduler type that wraps an `Executor` interface. Production uses asio, tests use a manual executor with virtual time. A thin Qt bridge turns core state snapshots into QML properties.

**Tech Stack:** C++26 (GCC 16), CMake 3.30+, stdexec with asioexec, Boost.Asio, libjpeg-turbo (TurboJPEG 3 API), quill, Catch2 3, Qt 6.12 (Quick, Multimedia, QuickTest), Nix flake.

**Spec:** `docs/superpowers/specs/2026-10-31-core-rewrite-design.md`

## Plan series

This is plan 1 of 10. Each plan ends with working, tested software.

1. **Foundation and walking skeleton** (this plan)
2. GPhoto2 camera library, reconnects, camera settings
3. Settings layers (box and event), simdjson 5.x with reflection, event folders
4. Collage sessions: templates, slot-sized decoding, rendering at print size, manual capture mode
5. Presentation and printing: print modes, copy counting, libcups printer
6. Storage: local primary, persistent upload queue, Nextcloud WebDAV
7. ESPHome devices: buzzers and camera LED on asio and Beast, LED effects
8. Phone download: web server with tokens, Wi-Fi and download QR codes
9. Admin menu and guest UI storyboard, Canvas Painter and Lottie packaging
10. Parity: remove the old `Photobox/` tree, rename the app, Doxygen published in CI

## Global Constraints

- No Qt headers, types or link dependency in any library under `Libs/` except `Libs/QtBridge` and `Libs/GuestUi`.
- C++26 with GCC 16. No C++26 contracts.
- One thread owns core state. Core code never locks. Heavy or blocking work runs on the worker executor and reports back to the core executor.
- All async work is owned by an async scope and is stopped and drained on shutdown. No detached work.
- Never decode a camera JPEG at full size when a smaller size is enough. Decoding uses TurboJPEG DCT scaling.
- Every piece of data has one owner. Image data is move-only and is passed by move or borrowed as a view (`std::span`, `ImageView`). No `std::shared_ptr` for data ownership in public interfaces. Reference counting hidden inside one class is allowed only with a comment saying why the lifetime cannot be expressed otherwise.
- After the preview is decoded, the camera JPEG is handed on by move (to local storage from plan 6 on). Everything that needs the photo later reads the stored file, so no one keeps the bytes in memory.
- Comments explain intent, are real and easy sentences, are short, and never join sentences with `;`. No comment is better than one that restates the code. Doc comments use Doxygen syntax.
- Commit messages follow Conventional Commits and carry no Claude co-author or attribution line.
- Every new library has its tests in `Tests/` next to it, run through CTest and `nix flake check`. No test depends on a path outside the build or source tree.
- Namespaces: `Pbox` for libraries, `Pbox::Testing` for test support, `Pbox::Ui` for the Qt bridge.
- File layout per library: `Include/Pbox/<Lib>/*.hpp`, `Source/*.cpp`, `Tests/*.cpp`, matching the existing PascalCase file naming.
- Every new file carries the SPDX header used in the repo (`GPL-3.0-or-later`, copyright Mathis Logemann).

## Review Focus

1. **A second start request during a countdown or capture** (double tap, impatient buzzer). The session must ignore it and capture exactly once. Pinned in Task 6.
2. **A camera that never answers a capture request.** The session must give up after the capture timeout and return to idle instead of hanging. Pinned in Task 6.
3. **Shutting down the app mid-countdown or mid-capture.** It must exit cleanly with no crash, hang or callback into destroyed objects. Pinned in Task 2 and Task 6.
4. **Capture bytes that are not a valid JPEG.** Decoding must fail with an error and the session must return to idle. Pinned in Task 4 and Task 6.
5. **Live view frames arriving faster than the GUI can show them.** Only the newest frame may be kept, so memory stays bounded. Pinned in Task 7.

---

### Task 1: New tree, test helper, logging and Doxygen

**Files:**
- Modify: `CMakeLists.txt` (add option, subdirectories, enable new tests)
- Modify: `.gitignore` (add `.superpowers/`)
- Modify: `Nix/devshell.nix` (add `doxygen`, `graphviz`)
- Create: `CMake/PhotoboxTargets.cmake`
- Create: `Libs/CMakeLists.txt`, `Apps/CMakeLists.txt`
- Create: `Libs/Logging/CMakeLists.txt`, `Libs/Logging/Include/Pbox/Logging/Logger.hpp`, `Libs/Logging/Source/Logger.cpp`
- Create: `Documentation/Doxyfile.in`
- Test: `Libs/Logging/Tests/Logger.test.cpp`

**Interfaces:**
- Produces:
  - CMake option `PHOTOBOX_BUILD_LEGACY` (default `ON`). When `OFF`, `Photobox/` is not added. The old tree keeps building until plan 10.
  - CMake function `photobox_library(<target> [QT])` in `CMake/PhotoboxTargets.cmake`: applies `-Wall -Wextra -Wpedantic`, C++26 and, unless `QT` is passed, checks at configure time that the target links no `Qt6::` target.
  - CMake function `photobox_add_tests(<name> SOURCES <files...> LIBS <targets...>)`: builds an executable linked to `Catch2::Catch2WithMain` plus the given libs and registers it with `catch_discover_tests`. Only active when `BUILD_TESTING` is on.
  - Target `Photobox::Logging2` (library target `PhotoboxLogging2`, renamed to `Photobox::Logging` in plan 10). Header `Pbox/Logging/Logger.hpp` with `void Pbox::setupLogging()`, `quill::Logger *Pbox::createLogger(std::string_view name)` and the `DEFINE_LOGGER(name)` macro with the same shape as the old one. Qt-free. The Qt message handler moves to the Qt bridge in Task 7.
  - Target `photobox_docs`, only if Doxygen is found, generating HTML from `Libs/` into `${CMAKE_BINARY_DIR}/docs`.

- [ ] **Step 1: Write the failing test** `Libs/Logging/Tests/Logger.test.cpp`

```cpp
TEST_CASE("Loggers are shared by name", "[logging]")
{
    Pbox::setupLogging();
    auto *first = Pbox::createLogger("camera");
    auto *second = Pbox::createLogger("camera");
    auto *other = Pbox::createLogger("printer");
    REQUIRE(first != nullptr);
    REQUIRE(first == second);
    REQUIRE(first != other);
}

TEST_CASE("Setting up logging twice is harmless", "[logging]")
{
    Pbox::setupLogging();
    Pbox::setupLogging();
    REQUIRE(Pbox::createLogger("general") != nullptr);
}
```

- [ ] **Step 2: Run it to verify it fails**

Run: `cmake --preset developer && cmake --build --preset developer --target LoggingTests`
Expected: FAIL to configure or compile because `Libs/Logging` does not exist yet.

- [ ] **Step 3: Create the CMake helpers, `Libs/`, `Apps/` and the logging library**

`Apps/CMakeLists.txt` stays empty until Task 8. Port the quill setup from `Photobox/Logging/src/Logger.cpp` without the Qt parts. `setupLogging()` must be idempotent. Add `.superpowers/` to `.gitignore`.

- [ ] **Step 4: Run tests to verify they pass**

Run: `cmake --build --preset developer --target LoggingTests && ctest --preset developer -R logging`
Expected: PASS, 2 tests.

- [ ] **Step 5: Add `Documentation/Doxyfile.in` and the `photobox_docs` target, and add `doxygen` and `graphviz` to the dev shell**

Doxygen input is `Libs/`, recursive, `EXTRACT_ALL = NO`, `WARN_IF_UNDOCUMENTED = NO`, `JAVADOC_AUTOBRIEF = YES`.
Run: `direnv reload && cmake --preset developer && cmake --build --preset developer --target photobox_docs`
Expected: `build/developer/docs/html/index.html` exists.

- [ ] **Step 6: Confirm the old app still builds and the flake check passes**

Run: `cmake --build --preset developer && nix flake check -L`
Expected: both succeed, and the logging tests appear in the check log.

- [ ] **Step 7: Commit**

```bash
git add CMakeLists.txt .gitignore Nix/devshell.nix CMake/PhotoboxTargets.cmake Libs Apps Documentation/Doxyfile.in
git commit -m "build: add new library tree with test helper, logging and doxygen"
```

---

### Task 2: Executor interface, scheduler and asio executor

**Files:**
- Create: `Libs/Core/CMakeLists.txt`
- Create: `Libs/Core/Include/Pbox/Core/Executor.hpp`
- Create: `Libs/Core/Include/Pbox/Core/Scheduler.hpp`
- Create: `Libs/Core/Include/Pbox/Core/AsioExecutor.hpp`, `Libs/Core/Source/AsioExecutor.cpp`
- Create: `Libs/Core/Include/Pbox/Core/Runtime.hpp`
- Test: `Libs/Core/Tests/AsioExecutor.test.cpp`, `Libs/Core/Tests/Scheduler.test.cpp`

**Interfaces:**
- Consumes: `photobox_library`, `photobox_add_tests` (Task 1).
- Produces (target `Photobox::Core2`, library `PhotoboxCore2`):

```cpp
namespace Pbox {
using Clock = std::chrono::steady_clock;
using Task = std::move_only_function<void()>;
using TimerId = std::uint64_t;

class Executor {
  public:
    virtual ~Executor() = default;
    virtual void post(Task task) = 0;                                // thread-safe
    virtual TimerId postAt(Clock::time_point when, Task task) = 0;   // thread-safe
    virtual bool cancel(TimerId id) = 0;   // true if the task had not run yet. Thread-safe.
    virtual Clock::time_point now() const = 0;
};

// The one scheduler type the core uses. Satisfies exec::timed_scheduler.
class ExecutorScheduler {
  public:
    explicit ExecutorScheduler(Executor &executor) noexcept;
    auto schedule() const noexcept;                         // sender: set_value() | set_stopped()
    auto schedule_after(Clock::duration delay) const noexcept;
    auto schedule_at(Clock::time_point when) const noexcept;
    Clock::time_point now() const noexcept;
    bool operator==(const ExecutorScheduler &) const noexcept = default;
};

class AsioExecutor final : public Executor {
  public:
    AsioExecutor(std::string thread_name, std::size_t thread_count = 1);
    ~AsioExecutor() override;   // calls stop()
    void stop();                // cancels timers, runs nothing new, joins threads. Idempotent.
    // Executor overrides
};

struct Runtime {
    ExecutorScheduler core;     // single thread, owns all core state
    ExecutorScheduler workers;  // blocking and heavy work
};
}
```

Timed senders complete with `set_stopped()` when the receiver's stop token fires before the deadline. They register a stop callback that calls `cancel(id)`, and only the side that wins (timer fired or cancel succeeded) completes the receiver. Tasks posted after `stop()` are dropped without running.

- [ ] **Step 1: Write the failing tests**

`AsioExecutor.test.cpp`:
- `"post runs the task on the executor thread"`: record `std::this_thread::get_id()` inside a posted task, wait with a `std::latch`, `REQUIRE(id != std::this_thread::get_id())`.
- `"postAt does not run before its deadline"`: post at `now() + 50ms`, `REQUIRE(elapsed >= 50ms)`.
- `"cancel prevents a pending timer"`: `postAt(now()+200ms)`, `REQUIRE(cancel(id))`, sleep 300 ms, `REQUIRE(ran == false)`. Then `REQUIRE_FALSE(cancel(id))`.
- `"stop with pending timers returns promptly"`: schedule 10 timers 10 s out, `stop()` must return in under 500 ms, and none of them ran.

`Scheduler.test.cpp`:
- `"schedule_after completes after the delay on the executor"`: `stdexec::sync_wait(stdexec::starts_on(sched, ...) )` style: `sync_wait(sched.schedule_after(30ms) | then(get thread id))` returns after at least 30 ms on the executor thread.
- `"schedule_after completes stopped when stop is requested"`: use `exec::when_any(sched.schedule_after(10s), sched.schedule_after(20ms))`. Must finish in under 1 s, proving the losing timer was cancelled.
- `"ExecutorScheduler satisfies exec::timed_scheduler"`: `STATIC_REQUIRE(exec::timed_scheduler<Pbox::ExecutorScheduler>)`.

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build --preset developer --target CoreTests`
Expected: compile errors, headers missing.

- [ ] **Step 3: Implement `Executor.hpp`, `Scheduler.hpp`, `AsioExecutor`, `Runtime.hpp`**

`AsioExecutor` owns a `boost::asio::io_context`, a work guard, and one `boost::asio::steady_timer` per pending timer in a map keyed by `TimerId`, guarded by a mutex (this is executor plumbing, not core state). Name threads with `pthread_setname_np`. `ExecutorScheduler` holds `Executor *`.

- [ ] **Step 4: Run tests to verify they pass**

Run: `cmake --build --preset developer --target CoreTests && ctest --preset developer -R "executor|schedule"`
Expected: PASS, 7 tests.

- [ ] **Step 5: Commit**

```bash
git add Libs/Core
git commit -m "feat(core): add executor interface, timed scheduler and asio executor"
```

---

### Task 3: Manual executor with virtual time

**Files:**
- Create: `Libs/TestSupport/CMakeLists.txt`
- Create: `Libs/TestSupport/Include/Pbox/Testing/ManualExecutor.hpp`, `Libs/TestSupport/Source/ManualExecutor.cpp`
- Test: `Libs/TestSupport/Tests/ManualExecutor.test.cpp`

**Interfaces:**
- Consumes: `Pbox::Executor`, `Pbox::ExecutorScheduler`, `Pbox::Runtime` (Task 2).
- Produces (target `Photobox::TestSupport`, only built with `BUILD_TESTING`):

```cpp
namespace Pbox::Testing {
class ManualExecutor final : public Executor {
  public:
    ManualExecutor();                       // virtual clock starts at Clock::time_point{}
    std::size_t runReady();                 // runs posted tasks and due timers until none are left, returns count
    std::size_t advanceBy(Clock::duration); // moves the clock step by step to each due timer, then runReady()
    std::size_t pendingTimers() const;
    // Executor overrides. now() returns the virtual time.
};

// One executor for both core and workers, so tests are fully deterministic.
struct ManualRuntime {
    ManualExecutor executor;
    Runtime runtime() { return {ExecutorScheduler{executor}, ExecutorScheduler{executor}}; }
};
}
```

`advanceBy` must run timers in deadline order, and a timer posted by a running task fires in the same call if its deadline falls inside the window.

- [ ] **Step 1: Write the failing tests**

- `"runReady runs posted tasks in order"`: post 3 tasks appending 1, 2, 3 to a vector, `REQUIRE(runReady() == 3)`, vector is `{1,2,3}`.
- `"timers fire only when virtual time reaches them"`: `postAt(now()+5s)`, `advanceBy(4s)` → not run, `advanceBy(1s)` → run.
- `"timers fire in deadline order"`: deadlines 3 s, 1 s, 2 s → order `{1,2,3}` after `advanceBy(3s)`.
- `"a timer scheduled by a timer inside the window fires in the same advance"`: at 1 s schedule another for +1 s, `advanceBy(3s)` runs both, and `now()` equals start + 3 s.
- `"schedule_after on a manual scheduler completes without real waiting"`: `exec::async_scope` spawns `sched.schedule_after(1h) | then(set flag)`, `advanceBy(1h)`, flag set, test runs in under 100 ms of real time.
- `"cancel removes a pending timer"`: `pendingTimers()` goes from 1 to 0 and the task never runs.

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build --preset developer --target TestSupportTests`
Expected: compile errors.

- [ ] **Step 3: Implement `ManualExecutor`** with a FIFO of ready tasks and a min-heap of `(deadline, sequence, id, task)`. Sequence keeps equal deadlines in posting order.

- [ ] **Step 4: Run tests to verify they pass**

Run: `ctest --preset developer -R manual`
Expected: PASS, 6 tests.

- [ ] **Step 5: Commit**

```bash
git add Libs/TestSupport
git commit -m "test: add manual executor with virtual time"
```

---

### Task 4: Imaging with scaled JPEG decoding

**Files:**
- Create: `Libs/Imaging/CMakeLists.txt`
- Create: `Libs/Imaging/Include/Pbox/Imaging/Image.hpp`
- Create: `Libs/Imaging/Include/Pbox/Imaging/Jpeg.hpp`, `Libs/Imaging/Source/Jpeg.cpp`
- Create: `Libs/Imaging/Include/Pbox/Imaging/TestPattern.hpp`, `Libs/Imaging/Source/TestPattern.cpp`
- Modify: `Nix/photobox.nix` (add `libjpeg_turbo` to `buildInputs`)
- Create: `Libs/Imaging/Include/Pbox/Imaging/FramePool.hpp`, `Libs/Imaging/Source/FramePool.cpp`
- Test: `Libs/Imaging/Tests/Jpeg.test.cpp`, `Libs/Imaging/Tests/FramePool.test.cpp`

**Interfaces:**
- Consumes: `photobox_library`, `photobox_add_tests` (Task 1).
- Produces (target `Photobox::Imaging`, Qt-free, links `libjpeg-turbo::turbojpeg` or the pkg-config `libturbojpeg`):

```cpp
namespace Pbox {
struct Size { int width{}; int height{}; bool operator==(const Size &) const = default; };

// Borrowed, tightly packed RGBA8888 pixels. Row stride is width * 4.
struct ImageView { Size size; std::span<const std::uint8_t> rgba; };

// Original camera bytes. Move-only, exactly one owner at a time.
class EncodedImage {
  public:
    EncodedImage() = default;
    explicit EncodedImage(std::vector<std::byte> bytes);
    EncodedImage(EncodedImage &&) noexcept = default;
    EncodedImage &operator=(EncodedImage &&) noexcept = default;
    EncodedImage(const EncodedImage &) = delete;
    EncodedImage &operator=(const EncodedImage &) = delete;
    std::span<const std::byte> bytes() const noexcept;
    std::vector<std::byte> release() && noexcept;   // hands the bytes on, for example to storage
};

// Owned RGBA8888 pixels. Move-only.
class PixelBuffer {
  public:
    PixelBuffer() = default;
    explicit PixelBuffer(Size size);                 // zero-filled
    PixelBuffer(PixelBuffer &&) noexcept = default;
    PixelBuffer &operator=(PixelBuffer &&) noexcept = default;
    PixelBuffer(const PixelBuffer &) = delete;
    PixelBuffer &operator=(const PixelBuffer &) = delete;
    Size size() const noexcept;
    std::span<std::uint8_t> rgba() noexcept;
    ImageView view() const noexcept;
};

class ImagingError : public std::runtime_error { using std::runtime_error::runtime_error; };

Size readJpegSize(std::span<const std::byte> jpeg);                          // header only, throws ImagingError
PixelBuffer decodeJpegScaled(std::span<const std::byte> jpeg, Size target);  // throws ImagingError
EncodedImage encodeJpeg(ImageView pixels, int quality = 90);                 // throws ImagingError on a size mismatch
void drawTestPattern(std::span<std::uint8_t> rgba, Size size, std::uint32_t seed); // deterministic gradient, seed shifts it
PixelBuffer makeTestPattern(Size size, std::uint32_t seed);

// A fixed set of reusable frame buffers for live view, so streaming at 30 fps
// allocates nothing per frame and memory stays bounded.
class FramePool {
  public:
    FramePool(Size max_size, std::size_t capacity);
    std::optional<PooledFrame> acquire(Size size);   // nullopt when all frames are in use or size exceeds max_size
    std::size_t available() const;                   // thread-safe
};

// Move-only. Returns its buffer to the pool when destroyed, from any thread.
// It stays valid even if the pool object is destroyed first.
class PooledFrame {
  public:
    Size size() const noexcept;
    std::span<std::uint8_t> rgba() noexcept;
    ImageView view() const noexcept;
};
}
```

`FramePool`'s buffer storage is the one place where hidden reference counting is allowed: frames travel to the GUI thread and may outlive the camera that owns the pool. The comment on it must say so.

`decodeJpegScaled` picks the smallest TurboJPEG scaling factor of at most 1 whose output is at least `target` in both dimensions. If none reaches that, it decodes at full size. It never upscales, so factors above 1 are skipped.

- [ ] **Step 1: Write the failing tests**

`Jpeg.test.cpp`:

```cpp
TEST_CASE("Scaled decoding picks the smallest size that still covers the target", "[imaging]")
{
    const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1600, 1200}, 1).view());
    REQUIRE(Pbox::readJpegSize(jpeg.bytes()) == Pbox::Size{1600, 1200});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {400, 300}).size() == Pbox::Size{400, 300});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {390, 290}).size() == Pbox::Size{400, 300});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {401, 300}).size() == Pbox::Size{600, 450});
    REQUIRE(Pbox::decodeJpegScaled(jpeg.bytes(), {4000, 4000}).size() == Pbox::Size{1600, 1200});
}
```

- `"Decoded buffers are tightly packed RGBA"`: a 64×32 round trip has `view().rgba.size() == 64 * 32 * 4`.
- `"Invalid JPEG bytes are reported as ImagingError"`: 100 bytes of `0x42` and an empty span both throw `ImagingError` from `readJpegSize` and `decodeJpegScaled`.
- `"Test patterns are deterministic per seed"`: same seed gives equal pixels, a different seed differs.
- `"Encoding a view whose size does not match its pixels is an error"`: `ImageView{{10, 10}, 12 bytes}` throws `ImagingError`.
- `"Releasing an encoded image hands over its bytes"`: `std::move(image).release()` returns the original bytes and leaves `bytes()` empty.

`FramePool.test.cpp`:
- `"acquire hands out at most capacity frames"`: capacity 2 → two frames, the third `acquire` is `nullopt`, `available() == 0`.
- `"a destroyed frame returns to the pool"`: drop one frame → `available() == 1` and `acquire` succeeds again, reusing the same buffer address.
- `"frames larger than the pool size are refused"`: `acquire({max.width + 1, max.height})` is `nullopt`.
- `"a frame outlives its pool"`: destroy the `FramePool` while holding a frame, write to the frame, then destroy it. No crash, clean under ASan.
- `"frames return from another thread"`: move a frame into a `std::jthread` that destroys it → `available()` is back to capacity after join.

The 401×300 case expects 600×450 because TurboJPEG offers a 3/8 factor (1600 × 3/8 = 600).

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build --preset developer --target ImagingTests`
Expected: compile errors.

- [ ] **Step 3: Implement with the TurboJPEG 3 API** (`tj3Init`, `tj3DecompressHeader`, `tj3GetScalingFactors`, `tj3SetScalingFactor`, `tj3Decompress8`, `tj3Compress8`). Handles are RAII-wrapped. Add `libjpeg_turbo` to `Nix/photobox.nix`.

- [ ] **Step 4: Run tests to verify they pass**

Run: `ctest --preset developer -R ImagingTests`
Expected: PASS, 11 tests, also under the `asan` and `tsan` presets.

- [ ] **Step 5: Commit**

```bash
git add Libs/Imaging Nix/photobox.nix CMakeLists.txt Libs/CMakeLists.txt
git commit -m "feat(imaging): add move-only images, scaled jpeg decoding and a frame pool"
```

---

### Task 5: Camera interface, test camera and fake camera

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/Camera.hpp`
- Create: `Libs/TestSupport/Include/Pbox/Testing/TestCamera.hpp`, `Libs/TestSupport/Source/TestCamera.cpp`
- Create: `Libs/Devices/CMakeLists.txt`, `Libs/Devices/FakeCamera/CMakeLists.txt`
- Create: `Libs/Devices/FakeCamera/Include/Pbox/Devices/FakeCamera.hpp`, `Libs/Devices/FakeCamera/Source/FakeCamera.cpp`
- Modify: `Libs/CMakeLists.txt`, `Libs/Core/CMakeLists.txt` (link `Photobox::Imaging`)
- Test: `Libs/TestSupport/Tests/TestCamera.test.cpp`, `Libs/Devices/FakeCamera/Tests/FakeCamera.test.cpp`

**Interfaces:**
- Consumes: `Runtime`, `ExecutorScheduler` (Task 2), `ManualRuntime` (Task 3), `EncodedImage`, `FramePool`, `PooledFrame`, `drawTestPattern`, `makeTestPattern`, `encodeJpeg` (Task 4).
- Produces:

```cpp
namespace Pbox {
using CaptureSender = exec::any_sender<exec::any_receiver<stdexec::completion_signatures<
    stdexec::set_value_t(EncodedImage), stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>>>;
using LiveViewSink = std::move_only_function<void(PooledFrame)>;

// What the core needs from any camera. Device libraries implement it.
class Camera {
  public:
    virtual ~Camera() = default;
    virtual CaptureSender capture() = 0;                 // may complete on any thread
    virtual void setLiveViewSink(LiveViewSink sink) = 0; // frames on any thread. An empty sink stops delivery.
};
}

namespace Pbox::Testing {
// A camera the test drives by hand.
class TestCamera final : public Camera {
  public:
    std::size_t pendingCaptures() const;
    void completeCapture(EncodedImage image);   // completes the oldest pending capture
    void failCapture(std::exception_ptr error);
    void pushFrame(PooledFrame frame);          // calls the sink if one is set
    // Camera overrides. Stop requests complete a pending capture with set_stopped.
};
}

namespace Pbox {
struct FakeCameraOptions {
    Size live_view_size{1280, 720};
    std::chrono::milliseconds frame_interval{33};
    Size capture_size{3000, 2000};
    std::size_t live_view_buffers{3};   // FramePool capacity. A frame is skipped when none is free.
};
// Stands in for a real camera in developer mode. Live view is a moving test pattern.
class FakeCamera final : public Camera {
  public:
    FakeCamera(Runtime runtime, FakeCameraOptions options = {});
    ~FakeCamera() override;   // terminates unless shutdown() completed (R8)
    auto shutdown();          // stops the frame loop, completes once its scope is empty
};
}
```

The exact `exec::any_sender` / `exec::any_receiver` spelling follows the pinned stdexec headers (the older `any_sender_of` is deprecated there).

- [ ] **Step 1: Write the failing tests**

`TestCamera.test.cpp`:
- `"a capture waits until the test completes it"`: spawn `camera.capture()` into an async scope storing the result, `REQUIRE(pendingCaptures() == 1)`, `completeCapture(img)`, the result's bytes start at the same address as the bytes passed in (moved, not copied).
- `"a stopped capture completes with set_stopped"`: request stop on the scope, `REQUIRE(pendingCaptures() == 0)` and a stopped flag set.
- `"frames reach the sink until it is cleared"`: count frames across `pushFrame` before and after `setLiveViewSink({})`.

`FakeCamera.test.cpp` (with `ManualRuntime`):
- `"live view delivers frames at the configured interval"`: interval 100 ms, set sink that drops each frame right away, `advanceBy(1s)`, between 9 and 11 frames, each of size `{1280,720}`.
- `"a slow consumer makes the camera skip frames instead of allocating"`: a sink that keeps every frame. After `advanceBy(1s)` exactly `live_view_buffers` frames were delivered.
- `"captures produce a JPEG of the configured size"`: `sync`-style via scope + `runReady()`, `readJpegSize(result) == Size{3000, 2000}`.
- `"shutting down the camera stops its frame loop"`: destroy, then `REQUIRE(executor.pendingTimers() == 0)`.

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build --preset developer --target TestSupportTests FakeCameraTests`
Expected: compile errors.

- [ ] **Step 3: Implement** `Camera.hpp`, `TestCamera` and `FakeCamera`. The fake camera's frame loop is a sender loop on `runtime.core` using `schedule_after(frame_interval)`, and frame and JPEG generation run on `runtime.workers`.

- [ ] **Step 4: Run tests to verify they pass**

Run: `ctest --preset developer -R "TestSupportTests|FakeCameraTests"`
Expected: PASS, the 3 new test camera tests, the 4 fake camera tests and the existing manual executor tests.

- [ ] **Step 5: Commit**

```bash
git add Libs/Core Libs/TestSupport Libs/Devices Libs/CMakeLists.txt
git commit -m "feat(core): add camera interface with test and fake cameras"
```

---

### Task 6: Single-photo session engine

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/GuestState.hpp`
- Create: `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`
- Test: `Libs/Core/Tests/Photobox.test.cpp`

**Interfaces:**
- Consumes: `Runtime` (Task 2), `ManualRuntime` (Task 3), `decodeJpegScaled`, `PixelBuffer`, `ImagingError` (Task 4), `Camera`, `TestCamera` (Task 5).
- Produces:

```cpp
namespace Pbox {
struct SessionDescription { std::string id; std::string name; std::uint32_t color_rgb{}; };

enum class GuestScreen { Idle, Countdown, Capturing, Preview };

// Delivered once per capture and moved to the receiver, which owns it from then on.
struct Preview { std::uint64_t capture_id{}; PixelBuffer image; };

// An immutable, cheap-to-copy picture of what guests should see. Published after every change.
struct GuestState {
    GuestScreen screen{GuestScreen::Idle};
    std::vector<SessionDescription> sessions;
    std::optional<std::string> active_session;
    int countdown_remaining{0};
    std::optional<std::uint64_t> preview_id;   // refers to a Preview delivered earlier
    std::uint64_t revision{0};
};

struct PhotoboxConfig {
    std::vector<SessionDescription> sessions;
    std::chrono::seconds countdown{3};
    std::chrono::seconds preview_duration{6};
    std::chrono::seconds capture_timeout{10};
    Size preview_size{1920, 1080};
};

using StateObserver = std::function<void(const GuestState &)>;
using PreviewObserver = std::move_only_function<void(Preview)>;

class Photobox {
  public:
    Photobox(Runtime runtime, Camera &camera, PhotoboxConfig config);
    ~Photobox();   // terminates unless shutdown() completed (R8)
    auto shutdown();   // stops any session, completes once all session work has drained
    void startSession(std::string session_id);       // thread-safe, hops to the core executor
    void setObserver(StateObserver observer);        // thread-safe. Called on the core executor, once right away with the current state.
    void setPreviewObserver(PreviewObserver observer); // thread-safe. Called on the core executor before the state that names the preview.
};
}
```

Flow: `Idle` → `startSession(id)` for a known id → `Countdown` with `countdown_remaining = countdown` → one publish per second down to 1 → `Capturing` and `camera.capture()` → on success, decode on workers to `preview_size`, then drop the JPEG (storage takes it from plan 6 on) → move the `Preview` to the preview observer, then publish `Preview` with `preview_id` set → after `preview_duration` → `Idle`. On capture error, decode error or `capture_timeout`, log it and go back to `Idle`. Unknown ids and requests outside `Idle` are ignored. `revision` increases by one per publish.

- [ ] **Step 1: Write the failing tests** (all with `ManualRuntime` and `TestCamera`, a config with session `{"single", "Einzelfoto", 0xC2185B}` and the defaults above)

- `"starts idle and lists the sessions"`: the first observed state has `screen == Idle`, `sessions.size() == 1` and `revision == 0`. Every later publish has a `revision` exactly one higher than the one before.
- `"a session counts down once per second and then captures"`: observed `countdown_remaining` sequence is `3, 2, 1` at `t = 0s, 1s, 2s`, and at `t = 3s` the screen is `Capturing` with `camera.pendingCaptures() == 1`.
- `"a finished capture shows a scaled preview and then returns to idle"`: complete with a 3000×2000 JPEG. The preview observer receives a 2250×1500 image (the 3/4 factor is the smallest that covers 1920×1080) before the state with `screen == Preview` and the matching `preview_id` is published. After `advanceBy(6s)` the screen is `Idle` and `preview_id` is empty.
- `"a second start request during a countdown is ignored"`: `startSession` at 0 s and again at 1 s. Exactly one capture is pending at 3 s, and the countdown sequence is unchanged.
- `"an unknown session id is ignored"`: `startSession("nope")` → still `Idle`, no new revision.
- `"a camera that never answers times out back to idle"`: never complete. At `t = 3s + 10s` the screen is `Idle` and `pendingCaptures() == 0` (the capture was stopped).
- `"a capture error returns to idle"`: `failCapture(...)` → `Idle`.
- `"invalid JPEG bytes return to idle"`: complete with 100 bytes of `0x42` → `Idle`, the preview observer is never called.
- `"shutting down mid-countdown is clean"`: start, `advanceBy(1s)`, destroy `Photobox`, `runReady()`, `REQUIRE(executor.pendingTimers() == 0)`, and the observer is not called after destruction.

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build --preset developer --target CoreTests`
Expected: compile errors.

- [ ] **Step 3: Implement `Photobox`** as a coroutine or sender chain per session spawned into an `exec::async_scope`. The countdown uses `schedule_after(1s)` steps. The capture races `camera.capture()` against `schedule_after(capture_timeout)` with `exec::when_any`. All state mutation and publishing happens on `runtime.core`.

- [ ] **Step 4: Run tests to verify they pass**

Run: `ctest --preset developer -R CoreTests`
Expected: PASS, the 9 new session tests and the earlier executor and scheduler tests.

- [ ] **Step 5: Commit**

```bash
git add Libs/Core
git commit -m "feat(core): add single photo session engine"
```

---

### Task 7: Qt bridge

**Files:**
- Create: `Libs/QtBridge/CMakeLists.txt` (`qt_add_qml_module`, URI `Photobox.Bridge`, STATIC)
- Create: `Libs/QtBridge/Include/Pbox/Ui/GuiDispatcher.hpp`, `Libs/QtBridge/Source/GuiDispatcher.cpp`
- Create: `Libs/QtBridge/Include/Pbox/Ui/SessionListModel.hpp`, `Libs/QtBridge/Source/SessionListModel.cpp`
- Create: `Libs/QtBridge/Include/Pbox/Ui/PreviewImageProvider.hpp`, `Libs/QtBridge/Source/PreviewImageProvider.cpp`
- Create: `Libs/QtBridge/Include/Pbox/Ui/LiveViewBridge.hpp`, `Libs/QtBridge/Source/LiveViewBridge.cpp`
- Create: `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, `Libs/QtBridge/Source/GuestViewModel.cpp`
- Create: `Libs/QtBridge/Include/Pbox/Ui/Backend.hpp`, `Libs/QtBridge/Source/Backend.cpp`
- Create: `Libs/QtBridge/Include/Pbox/Ui/QtLogging.hpp`, `Libs/QtBridge/Source/QtLogging.cpp`
- Test: `Libs/QtBridge/Tests/GuestViewModel.test.cpp`, `Libs/QtBridge/Tests/LiveViewBridge.test.cpp`, `Libs/QtBridge/Tests/QtTestMain.cpp`

**Interfaces:**
- Consumes: `Photobox`, `GuestState`, `GuestScreen`, `SessionDescription`, `Preview`, `PreviewObserver` (Task 6), `Camera`, `LiveViewSink` (Task 5), `PixelBuffer`, `PooledFrame`, `FramePool` (Task 4), `Pbox::setupLogging` (Task 1).
- Produces (namespace `Pbox::Ui`, `photobox_library(... QT)`):
  - `class GuiDispatcher`: `explicit GuiDispatcher(QObject *context)`, `void post(std::move_only_function<void()>)` thread-safe, runs on the context's thread, drops tasks after the context is destroyed.
  - `class SessionListModel : public QAbstractListModel` with roles `sessionId` (QString), `name` (QString), `color` (QColor). `void setSessions(const std::vector<SessionDescription> &)` resets only if the list changed.
  - `class PreviewImageProvider : public QQuickImageProvider` (Image type). `void store(std::uint64_t id, PixelBuffer image)` takes ownership by moving the buffer into a `QImage` (`Format_RGBA8888`) whose cleanup function frees it, so no pixels are copied. From then on Qt's own implicit sharing handles the image's lifetime. It keeps the two newest ids. `requestImage` for `"<id>"` returns that `QImage`. Mutex-guarded because Qt may call it from a loader thread.
  - `class LiveViewBridge : public QObject`, property `QVideoSink *videoSink` (read/write). `LiveViewSink sink()` returns a callable for the camera. Frames arriving from any thread are coalesced: only the newest pending frame is kept, an older pending one is dropped (and returns to its pool), and the newest is delivered on the GUI thread. The `QVideoFrame` wraps the `PooledFrame` through a `QAbstractVideoBuffer` subclass (public API since Qt 6.8), so pixels are not copied and the frame returns to the pool when Qt releases it.
  - `class GuestViewModel : public QObject`, `QML_ELEMENT`, `QML_UNCREATABLE`. Properties: `screen` (enum `Screen { Idle, Countdown, Capturing, Preview }` mirroring `GuestScreen`, `Q_ENUM`), `countdown` (int), `sessions` (`SessionListModel *`, CONSTANT), `previewSource` (QString, `"image://pbox-preview/<id>"` or empty), `liveView` (`LiveViewBridge *`, CONSTANT). `Q_INVOKABLE void startSession(const QString &id)`. Constructor `GuestViewModel(Photobox &, PreviewImageProvider &, QObject *parent = nullptr)` registers the observer and hops to the GUI thread with `GuiDispatcher`.
  - `class Backend : public QObject`, `QML_ELEMENT`, `QML_SINGLETON`, property `guest` (`GuestViewModel *`, CONSTANT). `static void setInstance(Backend *)` before loading QML, and `static Backend *create(QQmlEngine *, QJSEngine *)` returns that instance with C++ ownership.
  - `void Pbox::Ui::installQtMessageHandler()` forwarding Qt messages to quill (ported from the old logging lib).

- [ ] **Step 1: Write the failing tests** (Catch2 with a custom `QtTestMain.cpp` creating a `QGuiApplication`, run with `QT_QPA_PLATFORM=offscreen`)

`GuestViewModel.test.cpp` (with `ManualRuntime`, `TestCamera` and a real `Photobox`):
- `"the view model mirrors the countdown"`: `startSession("single")`, `runReady()`, `processEvents()` → `screen == Countdown` and `countdown == 3`. Then a `QSignalSpy` on `countdownChanged`, and twice `advanceBy(1s)` followed by `processEvents()` → `countdown == 1` and `spy.count() == 2`.
- `"sessions are exposed as a list model"`: `rowCount() == 1`, `data(index(0), sessionIdRole) == "single"`, color equals `QColor(0xC2185B)`.
- `"a preview becomes an image source"`: drive a capture to `Preview`, `previewSource` starts with `"image://pbox-preview/"`, and `provider.requestImage(id, ...)` returns a non-null image of 2250×1500.
- `"startSession from QML reaches the core"`: call `startSession("single")` on the view model, `runReady()`, `screen == Countdown`.

`LiveViewBridge.test.cpp`:
- `"bursts of frames keep only the newest"`: from a second `std::thread`, call the sink 100 times with pool frames tagged by seed (pool capacity 4), then `processEvents()`. The video sink received at most 2 frames, the last delivered one matches the last pushed seed, and after the sink drops its frame the pool is full again.
- `"no sink set means frames are dropped"`: pushing frames with `videoSink == nullptr` does not crash and allocates nothing pending (`hasPendingFrame() == false` helper, exposed for tests).

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build --preset developer --target QtBridgeTests`
Expected: compile errors.

- [ ] **Step 3: Implement the bridge classes**

`LiveViewBridge` keeps the pending frame in a mutex-guarded `std::optional<PooledFrame>` slot and posts one GUI task only when the slot goes from empty to full. The GUI task takes the frame, wraps it in a `QVideoFrame` (`Format_RGBA8888`) and calls `setVideoFrame`. `GuestViewModel` registers itself as the preview observer and hands each `Preview` to `PreviewImageProvider::store` on the GUI thread.

- [ ] **Step 4: Run tests to verify they pass**

Run: `QT_QPA_PLATFORM=offscreen ctest --preset developer -R QtBridgeTests`
Expected: PASS, 6 tests.

- [ ] **Step 5: Commit**

```bash
git add Libs/QtBridge Libs/CMakeLists.txt
git commit -m "feat(ui): add qt bridge with guest view model and live view"
```

---

### Task 8: Minimal guest UI and app

**Files:**
- Create: `Libs/GuestUi/CMakeLists.txt` (`qt_add_qml_module`, URI `Photobox.Guest`, STATIC)
- Create: `Libs/GuestUi/GuestWindow.qml`, `Libs/GuestUi/IdleScreen.qml`, `Libs/GuestUi/CountdownOverlay.qml`, `Libs/GuestUi/PreviewScreen.qml`
- Create: `Libs/GuestUi/Tests/CMakeLists.txt`, `Libs/GuestUi/Tests/tst_IdleScreen.qml`, `Libs/GuestUi/Tests/tst_CountdownOverlay.qml`, `Libs/GuestUi/Tests/main.cpp`
- Create: `Apps/Photobox/CMakeLists.txt`, `Apps/Photobox/main.cpp`
- Modify: `Apps/CMakeLists.txt`, `Libs/CMakeLists.txt`

**Interfaces:**
- Consumes: `Backend`, `GuestViewModel`, `LiveViewBridge`, `PreviewImageProvider`, `installQtMessageHandler` (Task 7), `Photobox`, `PhotoboxConfig` (Task 6), `FakeCamera` (Task 5), `AsioExecutor`, `Runtime` (Task 2), `setupLogging` (Task 1).
- Produces:
  - `IdleScreen.qml` with `required property var sessions` (a model with `sessionId`, `name`, `color` roles), `property alias videoSink` (the `VideoOutput`'s sink) and `signal sessionRequested(string sessionId)`. One button per session.
  - `CountdownOverlay.qml` with `property int value`, visible only when `value > 0`.
  - `PreviewScreen.qml` with `property url source`.
  - `GuestWindow.qml` binds `Backend.guest` to the screens. Screens take plain properties so they can be tested without the backend.
  - Executable target `PhotoboxNext` (renamed in plan 10). Options `--fullscreen` and `--quit-after-ms <n>`. It always uses `FakeCamera` in this plan, with two hard-coded sessions: `{"single", "Einzelfoto", 0xC2185B}` and `{"single-2", "Noch eins", 0x7B5E57}`. Core runs on `AsioExecutor("pbox-core")`, workers on `AsioExecutor("pbox-work", 2)`.

This plan uses plain Qt Quick Controls. The storyboard look comes in plan 9.

- [ ] **Step 1: Write the failing QML tests** (Qt Quick Test, registered with CTest as `GuestUiQmlTests`)

`tst_IdleScreen.qml`:
- `test_one_button_per_session`: a `ListModel` with 2 entries → 2 buttons found via `findChild` by `objectName: "sessionButton"`.
- `test_click_requests_session`: `SignalSpy` on `sessionRequested`, `mouseClick` on the second button → `spy.count === 1`, `spy.signalArguments[0][0] === "single-2"`.

`tst_CountdownOverlay.qml`:
- `test_hidden_at_zero`: `value: 0` → `visible === false`. `value: 2` → `visible === true` and its text shows `"2"`.

Smoke test registered in CTest: `PhotoboxNext --quit-after-ms 3000` with `QT_QPA_PLATFORM=offscreen` must exit with code 0.

- [ ] **Step 2: Run them to verify they fail**

Run: `cmake --build --preset developer --target GuestUiQmlTests PhotoboxNext`
Expected: build fails, QML files and app missing.

- [ ] **Step 3: Implement the QML screens, `GuestWindow.qml` and `Apps/Photobox/main.cpp`**

Use the `qt-development-skills:qt-qml` skill for the QML. `main.cpp` builds the executors, the runtime, `FakeCamera`, `Photobox`, `PreviewImageProvider` (registered as `pbox-preview`), `GuestViewModel` and `Backend`, connects `camera.setLiveViewSink(viewModel.liveView()->sink())`, then loads `Photobox.Guest/GuestWindow`. Shutdown order: engine, view model, `Photobox`, camera, executors.

- [ ] **Step 4: Run all tests and the smoke test**

Run: `cmake --build --preset developer && QT_QPA_PLATFORM=offscreen ctest --preset developer`
Expected: all tests in `Libs/` and the smoke test pass. Old-tree tests are unaffected.

- [ ] **Step 5: Try it by hand**

Run: `./build/developer/runtime/PhotoboxNext`
Expected: a moving test pattern, two session buttons, tapping one counts 3, 2, 1, then shows the preview for 6 s and returns to idle.

- [ ] **Step 6: Run the flake check**

Run: `nix flake check -L`
Expected: passes, with the new tests and the smoke test in the log.

- [ ] **Step 7: Commit**

```bash
git add Libs/GuestUi Apps Libs/CMakeLists.txt
git commit -m "feat(app): add walking skeleton guest app on the new core"
```
