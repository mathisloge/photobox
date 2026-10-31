# GPhoto2 Camera Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Drive a real camera through libgphoto2 from the Qt-free core: live view, captures, reconnects after drop-outs, camera health, and a curated set of camera settings. Sessions survive a camera that disappears for a while.

**Architecture:** A thin blocking `Device` layer wraps libgphoto2 with RAII handles and is the only code that touches gphoto2. An async `GPhoto2Camera` owns one device and runs all device calls on its own single-threaded camera executor. It implements the core's `Camera` and new `CameraSettings` interfaces and reports `DeviceHealth`. The core's `Photobox` reacts to health: it pauses sessions while the camera is gone and ends them after a recovery timeout.

**Tech Stack:** C++26 (GCC 16), stdexec, libgphoto2 2.5.34, libjpeg-turbo, Catch2 3, Qt 6.12 (bridge and QML only), CMake, Nix.

**Spec:** `docs/superpowers/specs/2026-10-31-core-rewrite-design.md` (sections "Camera", "Sessions", "Memory rules", "Testing")

**Builds on:** plan 1 (`docs/superpowers/plans/2026-10-31-01-foundation-skeleton.md`) as implemented on branch `rewrite/core`. Read `Libs/Core/Include/Pbox/Core/{Camera,Photobox,GuestState,Scheduler}.hpp`, `Libs/Imaging/Include/Pbox/Imaging/{Image,Jpeg,FramePool}.hpp`, `Libs/TestSupport/Include/Pbox/Testing/*.hpp` and `Libs/Devices/FakeCamera` before starting.

## Global Constraints

- Everything from plan 1's Global Constraints still applies. In short:
  - No Qt in `Libs/` except `QtBridge` and `GuestUi`.
  - Core state lives on the core executor and is never locked.
  - Image data is move-only (R7).
  - Components that own async work expose `shutdown()`, and their destructors never wait on an executor (R8).
  - Test files are named `<Name>.test.cpp`.
  - Comments explain intent in short real sentences, never join sentences with `;`, and use Doxygen for docs.
  - Commits use Conventional Commits with no Claude co-author or attribution line.
- Use coroutines (`exec::task`) where a sequential flow reads more clearly than a sender chain. This applies to the camera loop (connect, apply settings, preview or capture, wait) and the session's capture attempts in `Photobox`. Spawn them into the component's async scope with an environment whose `get_scheduler` is the executor they belong to, so every `co_await` resumes there. Prove that with a test before relying on it. Plain sender pipelines stay where they are short.
- `Camera.hpp` documents promises every camera must keep. A stop request completes a capture promptly with `set_stopped`. A device call already running finishes inside the camera's own scope and its result is dropped. `GPhoto2Camera` must keep these promises for queued and in-flight captures alike.
- Only `Libs/Devices/GPhoto2` includes gphoto2 headers. Its public headers expose no gphoto2 types.
- Every libgphoto2 call for one camera happens on that camera's executor, which has exactly one thread. libgphoto2 is not thread-safe per camera.
- The camera's JPEG is never decoded at full size. Live view frames are decoded straight into `FramePool` buffers.
- Curated settings and their gphoto2 name candidates, first match wins:
  - `focusmode`: `focusmode`, `focusmode2`
  - `iso`: `iso`, `isospeed`
  - `aperture`: `aperture`, `f-number`
  - `shutterspeed`: `shutterspeed`, `shutterspeed2`
  - `exposurecompensation`: `exposurecompensation`, `exposurecompensation2`
  - `autofocus`: `autofocusdrive`, `autofocus`
- Settings the camera does not report are left out, never shown as errors.
- Spec timing values: the camera recovery timeout is 30 s. While the camera is gone, guests see a "one moment" screen. If it does not come back in time, the session ends and the photos taken so far are kept (storage arrives in plan 6).

## Review Focus

1. **The camera is unplugged during a countdown.** Guests should see the waiting screen, and the countdown should pause and then continue from where it was once the camera is back. Pinned in Task 3.
2. **The camera is unplugged during a capture.** The capture should be asked for again after the reconnect, and exactly one photo should result. Pinned in Task 3 and Task 6.
3. **The camera never comes back.** After 30 s the session should end, and the box should accept a new session as soon as the camera returns. Pinned in Task 3.
4. **A guest presses start while the camera is disconnected.** Nothing should start, and the screen should show that the box is not ready. Pinned in Task 3 and Task 8.
5. **A live view preview bigger than the frame pool, or a camera that reports a setting value outside its own choices.** The frame should be skipped and the setting listed as it is, with no crash. Pinned in Task 1 and Task 4.

---

### Task 1: Decode live view straight into pool frames

**Files:**
- Modify: `Libs/Imaging/Include/Pbox/Imaging/FramePool.hpp`, `Libs/Imaging/Source/FramePool.cpp`
- Modify: `Libs/Imaging/Include/Pbox/Imaging/Jpeg.hpp`, `Libs/Imaging/Source/Jpeg.cpp`
- Test: `Libs/Imaging/Tests/Jpeg.test.cpp`, `Libs/Imaging/Tests/FramePool.test.cpp`

**Interfaces:**
- Consumes: `FramePool`, `PooledFrame`, `decodeJpegScaled`'s scaling helper (plan 1).
- Produces:

```cpp
namespace Pbox {
// FramePool
Size FramePool::maxSize() const noexcept;

/**
 * Decodes a live view JPEG directly into a pool frame.
 * Picks the smallest scaling factor (at most 1) whose output covers `target`
 * and fits the pool's max size. If none covers the target, the largest that
 * fits wins. Returns nothing when the pool has no free frame. Throws
 * ImagingError for bad data or when even the smallest factor does not fit.
 */
std::optional<PooledFrame> decodeJpegInto(std::span<const std::byte> jpeg, Size target, FramePool &pool);
}
```

- [ ] **Step 0: Carry-over from plan 1's final review.** In `CMake/PhotoboxTargets.cmake`, narrow the Qt include scan to Qt headers only: module paths like `QtCore/…` and class headers like `QString` (`Qt[A-Za-z]*/` or `Q[A-Z]`), so a project header such as `Queue.hpp` passes. Check it by temporarily adding `#include "Queue.hpp"` and `#include <QtCore/QString>` to a Qt-free source: the first must configure, the second must fail. Commit it on its own as `build: only flag real qt headers in the qt-free check`.
- [ ] **Step 1: Write the failing tests** in `Jpeg.test.cpp` (all with a 1600×1200 test-pattern JPEG)
  - `"decoding into a pool frame covers the target within the pool size"`: pool max `{1280, 960}`, target `{640, 360}` → frame size `{800, 600}`.
  - `"the largest fitting size wins when nothing covers the target"`: pool max `{1280, 720}`, target `{1280, 720}` → `{800, 600}` (3/4 gives 1200×900, which does not fit).
  - `"an empty pool skips the frame"`: pool capacity 1, hold its only frame → `decodeJpegInto` returns `std::nullopt`.
  - `"a preview too large for the pool is an error"`: pool max `{64, 48}` → throws `ImagingError` (1/8 is 200×150).
  - `"corrupt bytes are an error when decoding into the pool"`: 100 bytes of `0x42` → throws `ImagingError`, and the pool is still full afterwards.
  - In `FramePool.test.cpp`: `"the pool reports its max size"`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target ImagingTests`. Expected: compile errors.
- [ ] **Step 3: Implement** by sharing the factor search with `decodeJpegScaled` through one internal helper that takes an optional upper bound. Acquire the pool frame only after the header was read and a factor was chosen.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R ImagingTests` and the same with `asan`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(imaging): decode live view jpegs straight into pool frames`

---

### Task 2: Device health and the camera settings interface

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/DeviceHealth.hpp`, `Libs/Core/Include/Pbox/Core/CameraSettings.hpp`
- Modify: `Libs/Core/Include/Pbox/Core/Camera.hpp`, `Libs/Core/CMakeLists.txt`
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestCamera.hpp`, `Libs/TestSupport/Source/TestCamera.cpp`
- Modify: `Libs/Devices/FakeCamera/Include/Pbox/Devices/FakeCamera.hpp`, `Libs/Devices/FakeCamera/Source/FakeCamera.cpp`
- Test: `Libs/TestSupport/Tests/TestCamera.test.cpp`, `Libs/Devices/FakeCamera/Tests/FakeCamera.test.cpp`

**Interfaces:**
- Consumes: `Camera`, `TestCamera`, `FakeCamera`, `Testing::drive` (plan 1).
- Produces:

```cpp
namespace Pbox {
enum class DeviceHealth : std::uint8_t { Connecting, Ok, Error };
using HealthObserver = std::move_only_function<void(DeviceHealth)>;

// Camera gains:
/// Called right away with the current health and on every change, from any thread.
virtual void setHealthObserver(HealthObserver observer) = 0;

enum class SettingKind : std::uint8_t { Choice, Toggle, Range, Text, Action };

/// One curated camera setting as the admin menu shows it.
struct CameraSetting {
    std::string id;            // curated id, for example "iso"
    std::string label;         // the camera's own label
    SettingKind kind{SettingKind::Choice};
    std::string value;
    std::vector<std::string> choices;
    bool read_only{false};
    bool operator==(const CameraSetting &) const = default;
};

inline constexpr std::array<std::string_view, 6> kCuratedSettings{
    "focusmode", "iso", "aperture", "shutterspeed", "exposurecompensation", "autofocus"};

using StopQuery = exec::queries<stdexec::inplace_stop_token(stdexec::get_stop_token_t) noexcept>;
using SettingsSender = exec::any_sender<exec::any_receiver<stdexec::completion_signatures<
    stdexec::set_value_t(std::vector<CameraSetting>), stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>, StopQuery>>;
using DoneSender = exec::any_sender<exec::any_receiver<stdexec::completion_signatures<
    stdexec::set_value_t(), stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>, StopQuery>>;

/// Camera settings the admin menu can read and change.
class CameraSettings {
  public:
    virtual ~CameraSettings() = default;
    /// Only curated settings the camera actually has, in kCuratedSettings order.
    virtual SettingsSender readSettings() = 0;
    /// Fails with std::invalid_argument for an unknown id, a value outside the choices or a read-only setting.
    virtual DoneSender applySetting(std::string id, std::string value) = 0;
    virtual DoneSender focusNow() = 0;
    /// Remembered and applied after every connect. Entries the camera lacks are skipped.
    virtual void setDesiredSettings(std::map<std::string, std::string> settings) = 0;
};
}

namespace Pbox::Testing {
// TestCamera gains:
void setHealth(DeviceHealth health);   // notifies the observer, starts as Ok
DeviceHealth health() const;
}
// FakeCamera additionally implements CameraSettings with an in-memory set, and reports Ok.
```

Make `CaptureReceiver` in `Camera.hpp` reuse `StopQuery`. The FakeCamera's in-memory settings, current value first:
- `focusmode` (Choice): `One Shot` from {AI Focus, One Shot, AI Servo, Manual}
- `iso` (Choice): `Auto` from {Auto, 100, 200, 400, 800, 1600}
- `aperture` (Choice): `5.6` from {4, 5.6, 8, 11}
- `shutterspeed` (Choice): `1/125` from {1/30, 1/60, 1/125, 1/250}
- `exposurecompensation` (Choice): `0` from {-1, -0.5, 0, 0.5, 1}
- `autofocus` (Action)

- [ ] **Step 1: Write the failing tests**
  - TestCamera: `"health changes reach the observer"`. The observer gets `Ok` right away, then `Connecting` after `setHealth(Connecting)`.
  - FakeCamera:
    - `"the fake camera reports itself healthy"`.
    - `"fake settings can be read and changed"`. `readSettings()` returns 6 settings in curated order. `applySetting("iso", "400")`, then `readSettings()` shows `iso == "400"`.
    - `"invalid fake settings are rejected"`. `applySetting("iso", "123")` fails with `std::invalid_argument`. So does `applySetting("nope", "1")`.
    - `"desired settings apply to the fake camera"`. `setDesiredSettings({{"aperture", "8"}})` makes the next `readSettings()` show `aperture == "8"`.
  - Run every sender through `Testing::drive`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target TestSupportTests FakeCameraTests`. Expected: compile errors.
- [ ] **Step 3: Implement.** TestCamera keeps the observer and health on the test thread. FakeCamera runs its settings senders on `runtime.core` and keeps the values there.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R "TestSupportTests|FakeCameraTests|CoreTests"`. Expected: all pass. CoreTests still pass because `TestCamera` defaults to `Ok`.
- [ ] **Step 5: Commit** `feat(core): add camera health and the camera settings interface`

---

### Task 3: Sessions survive a camera drop-out

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/GuestState.hpp`, `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`
- Test: `Libs/Core/Tests/Photobox.test.cpp`

**Interfaces:**
- Consumes: `DeviceHealth`, `Camera::setHealthObserver`, `TestCamera::setHealth` (Task 2).
- Produces:
  - `GuestScreen::WaitingForCamera` appended to the enum.
  - `GuestState::camera_health` (`DeviceHealth`, initially `Connecting` until the camera reports).
  - `PhotoboxConfig::camera_recovery_timeout` (`std::chrono::seconds`, default `30`).

Behaviour (all on the core executor):
- The Photobox subscribes to camera health in its constructor. Every health change updates `camera_health` and publishes.
- **Idle:** `startSession` is ignored unless `camera_health == Ok`.
- **Countdown:** losing health switches the screen to `WaitingForCamera` and stops the ticks without changing `countdown_remaining`. When health returns within the recovery timeout, the screen goes back to `Countdown` and ticking restarts with a fresh one-second deadline.
- **Capturing:** losing health stops the current capture attempt (its timeout too) and shows `WaitingForCamera`. On recovery a new capture attempt starts. A late result of the stopped attempt must be ignored. Use one stop source per attempt.
- **No recovery:** if health is not back after `camera_recovery_timeout`, the session returns to Idle.
- **Preview:** losing health keeps showing the preview. There is nothing left to capture.

- [ ] **Step 1: Write the failing tests** (`ManualRuntime` plus `TestCamera`)
  - `"a session cannot start while the camera is not ready"`. Set health to `Connecting`, then `startSession`: the box stays `Idle` and `last().camera_health == Connecting`.
  - `"losing the camera during the countdown waits and then continues"`.
    - Start, advance 1 s (countdown 2), set health `Connecting` → `WaitingForCamera` with countdown still 2.
    - Advance 5 s and the countdown is still 2.
    - Set health `Ok` → `Countdown` 2. Advance 1 s → countdown 1. Advance 1 s → `Capturing`.
  - `"losing the camera during a capture asks again after the reconnect"`.
    - Advance to `Capturing` with 1 pending capture. Set health `Connecting` → `WaitingForCamera` and 0 pending captures.
    - Set health `Ok` → `Capturing` and 1 pending capture. Complete it → `Preview`.
    - Exactly one preview arrives.
  - `"a capture timeout does not fire while waiting for the camera"`. At `Capturing`, set health `Connecting`, advance 20 s, set health `Ok`. The screen is `Capturing` with 1 pending capture, not `Idle`.
  - `"a camera that does not come back ends the session"`.
    - At `Countdown`, set health `Connecting` and advance 30 s → `Idle`.
    - Set health `Ok` and start again → `Countdown`.
  - `"health changes are published"`. `last().camera_health` follows `Ok`, then `Error`, then `Ok` with a new revision each time.
  - `"losing the camera during the preview keeps the preview"`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target CoreTests`. Expected: compile errors for the new enum value and field.
- [ ] **Step 3: Implement** as described above. Each capture attempt gets a `stdexec::inplace_stop_source`, and the when_any race runs under `stdexec::write_env` with that token. Results that arrive for an attempt that is no longer current are dropped.
- [ ] **Step 4: Run tests.** Run `ctest --preset {developer,asan,tsan} -R CoreTests --repeat until-fail:3`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(core): pause sessions while the camera reconnects`

---

### Task 4: libgphoto2 device layer

**Files:**
- Create: `Libs/Devices/GPhoto2/CMakeLists.txt`
- Create: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/Device.hpp` (public, no gphoto2 types)
- Create: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/SettingNames.hpp`
- Create: `Libs/Devices/GPhoto2/Source/Handles.hpp` (RAII wrappers), `Source/Widget.hpp`, `Source/Widget.cpp`, `Source/LibGPhoto2Device.cpp`, `Source/SettingNames.cpp`
- Modify: `Libs/Devices/CMakeLists.txt`, `CMake/Options.cmake` (or root `CMakeLists.txt`) for `PHOTOBOX_HARDWARE_TESTS`
- Test: `Libs/Devices/GPhoto2/Tests/Widget.test.cpp`, `Libs/Devices/GPhoto2/Tests/SettingNames.test.cpp`, `Libs/Devices/GPhoto2/Tests/Hardware.test.cpp`

**Interfaces:**
- Consumes: `EncodedImage` (plan 1), `SettingKind`, `kCuratedSettings` (Task 2).
- Produces (library `PhotoboxGPhoto2Camera`, alias `Photobox::GPhoto2Camera`. The legacy tree already owns `Photobox::GPhoto2`. It links `PkgConfig::gphoto2` privately and is Qt-free. The test executable gets `Source/` as a private include directory for `Widget.hpp`.):

```cpp
namespace Pbox::GPhoto2 {
class Error : public std::runtime_error {
  public:
    Error(std::string_view what, int code);   // message includes gp_result_as_string(code)
    int code() const noexcept;
};

/// A gphoto2 config widget turned into plain data.
struct Widget {
    std::string name;
    std::string label;
    SettingKind kind{SettingKind::Text};
    std::string value;
    std::vector<std::string> choices;
    bool read_only{false};
};

/// One connected camera. Blocking and not thread-safe, so it lives on one executor.
class Device {
  public:
    virtual ~Device() = default;
    virtual std::string model() const = 0;
    virtual EncodedImage capturePreview() = 0;             // throws Error
    virtual EncodedImage capturePhoto() = 0;               // capture, download, then delete from the camera. Throws Error.
    virtual std::optional<Widget> readWidget(std::string_view name) = 0;  // nullopt if the camera lacks it
    virtual void writeWidget(std::string_view name, std::string_view value) = 0; // throws Error or std::invalid_argument
};

class DeviceFactory {
  public:
    virtual ~DeviceFactory() = default;
    /// Returns nothing when no camera is attached. Throws Error when one is found but fails to open.
    virtual std::unique_ptr<Device> connect() = 0;
};

std::unique_ptr<DeviceFactory> makeLibGPhoto2Factory();

/// Candidate gphoto2 names for a curated setting id, in priority order. Empty for unknown ids.
std::span<const std::string_view> namesFor(std::string_view setting_id);
}

// Source/Widget.hpp (internal, used by tests through a test-only include path)
namespace Pbox::GPhoto2::Detail {
Widget toWidget(CameraWidget *widget);                                 // throws Error
void assignValue(CameraWidget *widget, std::string_view value);       // validates by kind, throws std::invalid_argument
}
```

Widget mapping:

| gphoto2 widget type | `SettingKind` | Value handling |
|---|---|---|
| `GP_WIDGET_RADIO`, `GP_WIDGET_MENU` | Choice | The value is listed as it is, even if it is not one of the choices (Review Focus 5). Writing accepts only one of the choices. |
| `GP_WIDGET_TOGGLE` | Toggle | Read as `"0"` or `"1"`. Writing accepts only those. |
| `GP_WIDGET_RANGE` | Range | The value is formatted with `std::format("{}", float)`. Writing parses a float within min and max. |
| `GP_WIDGET_TEXT` | Text | Any string. |
| `GP_WIDGET_BUTTON` | Action | Value is empty. |

`read_only` comes from `gp_widget_get_readonly`. Writes use `gp_camera_get_single_config` / `gp_camera_set_single_config`.

`capturePhoto`:
1. `gp_camera_capture(GP_CAPTURE_IMAGE)`, then `gp_camera_file_get(GP_FILE_TYPE_NORMAL)`.
2. Copy the bytes out of the `CameraFile` once into the `EncodedImage`.
3. `gp_camera_file_delete`. A failure here is logged only, because the photo is already safe.

`connect` uses `gp_camera_autodetect`, takes the first camera, sets abilities and port info like the old `Photobox/GPhoto2/Source/GPhoto2Integration.cpp`, and calls `gp_camera_init`. The context error and status callbacks forward to a `gphoto2` logger.

- [ ] **Step 1: Write the failing tests**
  - `Widget.test.cpp`: build real widgets with `gp_widget_new`, `gp_widget_add_choice` and `gp_widget_set_value`, with no camera involved.
    - `"radio widgets become choices"`: name `iso`, choices `{Auto, 100, 200}`, value `100` → kind `Choice`, 3 choices, value `"100"`.
    - `"a value outside the choices is still listed"`: value `"6400"` on the same widget → value `"6400"`.
    - `"toggles read as 0 or 1"`.
    - `"ranges format their value"`: range -2..2 step 0.5 with value 0.5 → value `"0.5"`.
    - `"read-only widgets are marked"`.
    - `"assigning a value outside the choices is rejected"` → `std::invalid_argument`.
    - `"assigning a range value outside its bounds is rejected"` → `std::invalid_argument`.
    - `"assigning a toggle accepts only 0 and 1"`.
  - `SettingNames.test.cpp`:
    - `"each curated setting has candidate names"`: every id in `kCuratedSettings` has a non-empty list.
    - `"aperture prefers aperture over f-number"`.
    - `"unknown ids have no names"`.
  - `Hardware.test.cpp`, tagged `[hardware]`:
    - `"a connected camera captures a preview"`: `readJpegSize` succeeds.
    - `"a connected camera captures a photo"`: size at least 1000 pixels wide.
    - `"a connected camera reports curated settings"`: at least one curated id resolves.
    - Each of these tests calls `SKIP()` when `connect()` returns nothing.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target GPhoto2Tests`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - Add `option(PHOTOBOX_HARDWARE_TESTS "Run tests that need a real camera" OFF)`.
  - Build the hardware tests into a separate executable `GPhoto2HardwareTests`. Register it only when the option is ON, so CI never needs a camera.
  - `Handles.hpp` holds `std::unique_ptr` deleters for context, camera (exit plus free), camera list, abilities list, port info list, file and widget (`gp_widget_free` on the root only).
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R GPhoto2Tests` and the same with `asan`. Expected: all pass with no camera attached. If one is attached, `cmake -DPHOTOBOX_HARDWARE_TESTS=ON` plus `ctest -R GPhoto2HardwareTests` should pass too.
- [ ] **Step 5: Commit** `feat(devices): add libgphoto2 device layer`

---

### Task 5: Integration tests against libgphoto2's virtual camera

libgphoto2 ships a virtual PTP camera, `vcamera`, as an optional port driver (`vusb`). nixpkgs builds without it. A test-only variant lets CI run the real libgphoto2 and its `ptp2` camera driver with no hardware attached.

What the virtual camera can do:
- It reports a capture by duplicating a JPEG from the folder named in `VCAMERADIR`.
- It exposes the PTP properties f-number (0x5007), shutter speed (0x500D) and exposure bias (0x5010).
- It has no live view, so previews are expected to fail with `GPhoto2::Error`.

**Files:**
- Modify: `Nix/overlay.nix` (add `libgphoto2-vcamera`)
- Modify: `Nix/photobox.nix` (`checkInputs` plus the CMake flag), `Nix/devshell.nix` (export the prefix)
- Modify: `Libs/Devices/GPhoto2/CMakeLists.txt`, root `CMakeLists.txt` (cache variable `PHOTOBOX_VCAMERA_PREFIX`)
- Test: `Libs/Devices/GPhoto2/Tests/VirtualCamera.test.cpp`

**Interfaces:**
- Consumes: `makeLibGPhoto2Factory`, `Device`, `namesFor`, `Error` (Task 4), `GPhoto2Camera` and `CameraSettings` once Tasks 6 and 7 exist (see the end of this task), `encodeJpeg`, `makeTestPattern`, `readJpegSize` (plan 1).
- Produces:
  - Nix package `libgphoto2-vcamera`. It is `prev.libgphoto2.overrideAttrs` with `configureFlags ++ [ "--enable-vusb" ]` and `doInstallCheck = false`. Its `postInstall` deletes every iolib except `vusb.so` and every camlib except `ptp2.so`, so pointing libgphoto2 at it can never pick up a real USB camera. It is used only by tests and never by the app.
  - CMake cache variable `PHOTOBOX_VCAMERA_PREFIX`. When it is set, `GPhoto2VirtualCameraTests` is built and registered. Its CTest `ENVIRONMENT` sets `IOLIBS` and `CAMLIBS` to the iolib and camlib folders found under the prefix with `file(GLOB)`. The test itself sets `VCAMERADIR`. When the variable is empty, nothing is registered.
  - The Nix package passes `-DPHOTOBOX_VCAMERA_PREFIX=${libgphoto2-vcamera}` and the dev shell exports `PHOTOBOX_VCAMERA_PREFIX`. The developer preset reads it with `$env{PHOTOBOX_VCAMERA_PREFIX}`.

- [ ] **Step 1: Add the Nix package** and check that `nix build .#libgphoto2-vcamera` produces a `lib/libgphoto2_port/*/vusb.so` and nothing else in that folder. Expose it in `flake.nix` under `packages` next to `stdexec`.
- [ ] **Step 2: Write the failing tests** in `VirtualCamera.test.cpp`. Each test case writes a 1200×800 test-pattern JPEG with `encodeJpeg` into a fresh temporary folder and points `VCAMERADIR` at it before connecting.
  - `"the virtual camera is found and opened"`: `connect()` returns a device and `model()` is not empty.
  - `"a capture returns the JPEG from the camera folder"`: `capturePhoto()` → `readJpegSize == {1200, 800}`.
  - `"the virtual camera has no live view"`: `capturePreview()` throws `GPhoto2::Error`.
  - `"aperture is found under its PTP name"`:
    - `readWidget("aperture")` is empty.
    - The first name from `namesFor("aperture")` that `readWidget` finds is `"f-number"`. It is a Choice with at least two choices.
  - `"changing the aperture sticks"`: write the second choice of `f-number` and read it back.
  - `"shutter speed and exposure compensation are readable"`: both resolve through `namesFor`.
  - `"an invalid aperture is rejected"`: writing `"0.1"` → `std::invalid_argument`.
- [ ] **Step 3: Run them to verify they fail.** Run `cmake --preset developer && cmake --build --preset developer --target GPhoto2VirtualCameraTests` inside the dev shell. Expected: build or test failures until the CMake wiring exists.
- [ ] **Step 4: Wire CMake and make the tests pass.** If the real `ptp2` driver names a property differently from the table in Global Constraints, add the real name to the candidate list in `SettingNames.cpp` and keep the test asserting the real name. The integration test is the authority on gphoto2's names.
- [ ] **Step 5: Run tests.** Run `ctest --preset developer -R GPhoto2VirtualCameraTests` and `nix flake check -L`. Expected: all pass, and the flake check log lists the virtual camera tests.
- [ ] **Step 6: Commit** `test(devices): run libgphoto2 against its virtual camera`.

Tasks 6 and 7 each add one case to `VirtualCamera.test.cpp`:
- **Task 6:** `"the async camera connects to the virtual camera and captures"`. It uses `GPhoto2Camera` on real `AsioExecutor`s, waits for health `Ok`, and `sync_wait`s a capture with a 10 s timeout.
- **Task 7:** `"curated settings read from the virtual camera"`. `readSettings()` contains `aperture`, `shutterspeed` and `exposurecompensation`, and no `focusmode`.

---

### Task 6: Async GPhoto2 camera with reconnects

**Files:**
- Create: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp`, `Libs/Devices/GPhoto2/Source/GPhoto2Camera.cpp`
- Create: `Libs/Devices/GPhoto2/Tests/FakeDevice.hpp` (test-only scripted device and factory)
- Test: `Libs/Devices/GPhoto2/Tests/GPhoto2Camera.test.cpp`

**Interfaces:**
- Consumes: `Device`, `DeviceFactory`, `Error` (Task 4), `Camera`, `DeviceHealth`, `HealthObserver`, `CaptureSender`, `LiveViewSink` (Task 2, plan 1), `decodeJpegInto`, `FramePool` (Task 1), `Runtime`, `ExecutorScheduler`, `ManualRuntime`, `drive` (plan 1).
- Produces:

```cpp
namespace Pbox {
struct GPhoto2CameraOptions {
    Size live_view_target{1280, 720};
    Size live_view_max{1280, 960};          // FramePool size, fits common Canon and Nikon previews
    std::size_t live_view_buffers{3};
    std::chrono::milliseconds live_view_interval{40};
    std::chrono::milliseconds reconnect_interval{1000};
    std::chrono::milliseconds busy_retry_interval{250};
    std::chrono::milliseconds busy_retry_limit{3000};
    int preview_failures_before_reconnect{5};
};

/// A real camera through libgphoto2. All device calls run on `camera_thread`, which must have one thread.
class GPhoto2Camera final : public Camera, public CameraSettings {
  public:
    GPhoto2Camera(ExecutorScheduler camera_thread, Runtime runtime,
                  std::unique_ptr<GPhoto2::DeviceFactory> factory, GPhoto2CameraOptions options = {});
    ~GPhoto2Camera() override;          // terminates unless shutdown() completed (R8)
    auto shutdown();                     // stops the loop, fails pending captures with set_stopped, closes the device
    // Camera and CameraSettings overrides (CameraSettings bodies come in Task 7)
};
}
```

Behaviour of the camera loop (one step at a time on `camera_thread`):
- **No device:** health is `Connecting`. Call `factory->connect()`.
  - It returns nothing: try again after `reconnect_interval`.
  - It throws: health becomes `Error`, log it and try again after `reconnect_interval`.
  - It returns a device: health becomes `Ok`, apply the desired settings (Task 7), and continue right away.
- **Device and a pending capture:** `capturePhoto()` completes the oldest capture with its `EncodedImage`.
  - If it throws an error that means the camera is gone (`Error::deviceLost()`: I/O, USB, timeout, unknown model), the device is dropped and health becomes `Connecting` **first**, then that capture fails with the error, and the loop reconnects. The order matters: the core must see the camera loss before the failure, so it waits for the camera instead of ending the session (ledger R4). Test: `"a failed capture reports the camera loss before the error"`.
  - A capture that fails with `GP_ERROR_CAMERA_BUSY` ("I/O in progress") keeps the device and is retried every 250 ms for up to 3 s. Only then does that capture fail, and the device still stays connected. The user's EOS 1300D reports this now and then when a photo follows live view. A failed Canon autofocus is not busy: libgphoto2 2.5.34 reports it as plain `GP_ERROR`, which fails that capture and keeps the device (ledger R5, R6). Tests:
    - `"a busy camera is asked again until it takes the photo"`: busy twice, then a photo → the capture completes with the photo, health stays Ok, connect was called once.
    - `"a camera that stays busy fails the capture but stays connected"`: busy for over 3 s → the capture fails, and health is still Ok.
  - Captures always go before previews.
- **Device and a live view sink:** `capturePreview()`, then `decodeJpegInto` on `runtime.workers` into the pool, then deliver to the sink (same pattern as FakeCamera).
  - A frame that does not fit or finds the pool empty is skipped and logged at debug level.
  - `preview_failures_before_reconnect` previews in a row that fail with a lost-device error drop the device. Other preview errors only skip that frame (ledger R6).
  - The next step comes after `live_view_interval`.
- **Device and nothing to do:** wait `live_view_interval`.
- **Captures without a device:** they wait in the queue until a device is connected. The core bounds that wait with its own timeouts.
- **Stopping a capture:** a queued capture leaves the queue and completes with `set_stopped` right away. A capture whose `capturePhoto()` is already running also completes with `set_stopped` right away. The device call finishes on the camera thread and its photo is dropped, so the core's capture timeout and `shutdown()` never wait for a slow camera.
- **Health observer:** called on `camera_thread`, right away with the current value and on every change.

- [ ] **Step 1: Write the failing tests** with `ManualRuntime` used for both the camera thread and the runtime, and a scripted `FakeDevice`. The fake device has queues of preview results and capture results (an `EncodedImage` or an exception) and counts calls. `FakeFactory` returns a scripted sequence of nothing, a device or a throw.
  - `"connecting reports Connecting and then Ok"`.
  - `"without a camera it retries every reconnect interval"`: the factory returns nothing three times, then a device. The connect count is 4 after `advanceBy(3s)`, and health is `Ok`.
  - `"live view frames are decoded into the pool and delivered"`: preview JPEG 1024×680 → frames of size `{1024, 680}`.
  - `"an oversized preview is skipped"`: an 8000×6000 preview with `live_view_max {640, 480}`. Even 1/8 gives 1000×750, which does not fit. No frame reaches the sink, and the next preview (1024×680, with `live_view_max` at its default) is delivered again.
  - `"a capture takes priority over the next preview"`.
  - `"a capture requested while disconnected waits for the camera"`: request with no device, then the factory delivers one and the capture completes.
  - `"repeated preview failures reconnect"`: 5 failures → health `Connecting` and connect is called again.
  - `"a failed capture reports the error and reconnects"`.
  - `"a stopped capture leaves the queue"`.
  - `"stopping a capture that is already running completes at once"`: the fake device blocks `capturePhoto` until the test releases it. Stop the capture, and it completes stopped before the release. After the release, the dropped photo goes nowhere and the loop continues.
  - `"shutdown closes the device and stops all timers"`: the device destructor ran, `pendingTimers() == 0`, and a pending capture completed stopped.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target GPhoto2Tests`. Expected: compile errors.
- [ ] **Step 3: Implement.** The capture queue holds operation pointers like TestCamera, but it is only touched on `camera_thread`. Start and stop hop there through the scheduler. The loop is a chain of `onCameraAfter(delay, step)` spawns in an `exec::async_scope`.
- [ ] **Step 4: Run tests.** Run `ctest --preset {developer,asan,tsan} -R GPhoto2Tests --repeat until-fail:3`. Expected: all pass. Add the virtual camera case listed at the end of Task 5 and run `ctest -R GPhoto2VirtualCameraTests`.
- [ ] **Step 5: Commit** `feat(devices): add async gphoto2 camera with reconnects`

---

### Task 7: Camera settings on the GPhoto2 camera

**Files:**
- Modify: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp`, `Libs/Devices/GPhoto2/Source/GPhoto2Camera.cpp`
- Modify: `Libs/Devices/GPhoto2/Tests/FakeDevice.hpp`
- Test: `Libs/Devices/GPhoto2/Tests/GPhoto2CameraSettings.test.cpp`

**Interfaces:**
- Consumes: `CameraSettings`, `CameraSetting`, `kCuratedSettings` (Task 2), `namesFor`, `Widget` (Task 4), `GPhoto2Camera` (Task 6).
- Produces: the `CameraSettings` overrides of `GPhoto2Camera`.

Behaviour (device calls on `camera_thread`):
- `readSettings()`: for each curated id, use the first name from `namesFor` that `readWidget` finds. The result uses the curated id with the camera's label, kind, value and choices.
- `applySetting(id, value)`:
  - Unknown id → `std::invalid_argument`.
  - No device → `GPhoto2::Error` with the message "camera not connected".
  - The camera lacks every candidate name → `std::invalid_argument`.
  - Otherwise `writeWidget`. A read-only widget → `std::invalid_argument`.
- `focusNow()`: writes `"1"` to the `autofocus` name. It fails like `applySetting` when the camera has none.
- `setDesiredSettings`: stored on `camera_thread` and applied right after every connect. Failures are logged per setting and never stop the connect.

- [ ] **Step 1: Write the failing tests** with a `FakeDevice` exposing widgets `iso` (Choice), `f-number` (Choice, Nikon naming) and `autofocusdrive` (Toggle):
  - `"settings use the first name the camera knows"`: `aperture` resolves via `f-number`, and its id in the result is `"aperture"`.
  - `"settings the camera lacks are left out"`: `focusmode`, `shutterspeed` and `exposurecompensation` are absent.
  - `"applying a setting writes the resolved name"`.
  - `"applying while disconnected fails"`.
  - `"applying an unknown id fails"`.
  - `"focus now drives autofocus"`: `autofocusdrive` written as `"1"`.
  - `"desired settings are applied after every reconnect"`: set `{iso: 400}`, connect → written. Force a reconnect → written again.
  - `"a failing desired setting does not block the connect"`: health still becomes `Ok`.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run tests.** Run `ctest --preset {developer,asan} -R "GPhoto2Tests|GPhoto2VirtualCameraTests"`, including the new virtual camera case from Task 5. Expected: all pass.
- [ ] **Step 5: Commit** `feat(devices): read and change curated camera settings`

---

### Task 8: Show camera trouble to guests and run the real camera in the app

**Files:**
- Modify: `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, `Libs/QtBridge/Source/GuestViewModel.cpp`, `Libs/QtBridge/Tests/GuestViewModel.test.cpp`
- Create: `Libs/GuestUi/WaitingOverlay.qml`, `Libs/GuestUi/Tests/tst_WaitingOverlay.qml`
- Modify: `Libs/GuestUi/GuestWindow.qml`, `Libs/GuestUi/CMakeLists.txt`
- Modify: `Apps/Photobox/main.cpp`, `Apps/Photobox/CMakeLists.txt`

**Interfaces:**
- Consumes: `GuestScreen::WaitingForCamera`, `GuestState::camera_health` (Task 3), `GPhoto2Camera`, `makeLibGPhoto2Factory` (Tasks 4 and 6), `FakeCamera` (plan 1).
- Produces:
  - `GuestViewModel::Screen::WaitingForCamera`.
  - Property `cameraReady` (bool, NOTIFY `cameraReadyChanged`), true when `camera_health == Ok`.
  - `WaitingOverlay.qml` with `property bool active` and a centred label `qsTr("Einen Moment bitte …")`, visible only when `active`.
  - App option `--camera <gphoto2|fake>`, default `gphoto2`. The gphoto2 camera runs on `AsioExecutor("pbox-camera")`, which is stopped after the other two executors' users have shut down.
  - The smoke test passes `--camera fake`.

- [ ] **Step 1: Write the failing tests**
  - `GuestViewModel.test.cpp`:
    - `"camera readiness follows the camera health"`: `TestCamera::setHealth(Connecting)` → `cameraReady == false` with one `cameraReadyChanged`.
    - `"waiting for the camera is a screen"`: during the countdown, lose health → `screen == WaitingForCamera`.
  - `tst_WaitingOverlay.qml`: `test_visible_only_when_active`.
  - Keep `tst_IdleScreen.qml` green. GuestWindow sets `acceptsInput: screen === Idle && cameraReady`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target QtBridgeTests GuestUiQmlTests`. Expected: compile and QML errors.
- [ ] **Step 3: Implement** the view model properties, the overlay, the GuestWindow wiring and the app option. Shutdown order in `main`: Photobox, camera, then executors. Also fix the carry-over from plan 1's final review:
  - Wrap the body of `main` in a `try`/`catch` that logs the exception and returns `EXIT_FAILURE`, so the `ShutdownGuard`s really run during unwinding. Without a catch, GCC terminates without unwinding.
  - Declare the inner guard after `QQmlApplicationEngine`, so the camera and Photobox shut down while the engine still exists.
  - Add a smoke test variant that proves the catch path. A hidden `--throw-after-start` option in debug builds is enough. Expected: exit code 1, the logged message, no "destroyed before shutdown()".
- [ ] **Step 4: Run all tests.** Run `cmake --build --preset developer && ctest --preset developer`, then the `asan` and `tsan` presets, then `nix flake check -L`. Expected: all pass.
- [ ] **Step 5: Try it with a camera if one is available.** Run `./build/developer/runtime/PhotoboxNext`. Expected:
  - The status says the camera is connecting until one is plugged in, and then the live view appears.
  - A session captures a real photo.
  - Unplugging during a countdown shows "Einen Moment bitte …", and plugging back in continues the session.
- [ ] **Step 6: Commit** `feat(app): run the gphoto2 camera and show camera trouble to guests`
