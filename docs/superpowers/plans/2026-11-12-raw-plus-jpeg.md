# RAW+JPEG Captures Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A camera set to RAW+JPEG delivers both files. The JPEG drives everything guests see, and the RAW goes to the event folder and every upload target. An admin option keeps the photos on the camera's card. The guest screen warns when the box's disk gets low.

**Architecture:**
- **Capture result.** A new Core header `CameraPhoto.hpp` defines `RawPhoto` and `CameraPhoto`, and `Camera::capture()` completes with `CameraPhoto`.
- **Device.** The GPhoto2 device collects every file a capture adds and sorts them into JPEG and RAW. It deletes them unless photos stay on the camera.
- **Sessions and storage.** Sessions pass the RAW through `SessionContext::keep()`. `PhotoStorage::keep()` writes it next to its JPEG under the same stem and queues it after the JPEG.
- **Device flow.** The capture flow sits behind a small `CaptureIo` seam, so leftovers, late files and failures are unit tested without a camera.
- **Free space.** Storage measures free space, caches it and tells an observer. `Photobox` turns that into a warning in `GuestState`, and `GuestViewModel` and the guest QML show it.

**Tech Stack:** C++26 with GCC 16, stdexec (`stdexec::task`), libgphoto2, Boost.Scope, Qt 6.12 / QML, Catch2, Qt Quick Test, CMake.

**Spec:** `docs/superpowers/specs/2026-11-12-raw-plus-jpeg-design.md`

## Global Constraints

- A JPEG-only camera behaves as today. Existing test assertions do not change, except where a type changes from `EncodedImage` to `CameraPhoto`.
- A shot is never lost or failed because only its RAW could not be downloaded or written.
- A RAW and its JPEG always share one stem: `<stem>.jpg` and `<stem>.<EXT>`, with the extension as the camera wrote it (such as `CR3`).
- The shot preview, the collage, prints and the phone download only ever use the JPEG. The download server stays `.jpg`-only.
- The low-space limit is `2'000'000'000` bytes (decimal GB), a constant, not a setting. Free space is measured after every write and every 30 s.
- The default `capture_timeout` is 15 s in `EventSettings`, the default a new event gets. `PhotoboxConfig` and `SessionTimings` keep their 10 s code defaults, because production copies the event's value (`PhotoboxConfig.cpp:87`) and existing tests advance 10 s on them.
- A file the camera reports before a capture starts is never taken as that shot's JPEG or RAW. Stems are not used for pairing, because cameras in RAM mode name the two files of one shot `capt0000.jpg` and `capt0001.cr2`.
- German UI text:
  - Guest warning while low: `Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid.`
  - Guest warning while saves fail: `Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid.`
  - Admin toggle: `Fotos auf der Kamera behalten`
  - Admin note: `Diese Kamera kann die Fotos nicht auf ihrer Speicherkarte behalten. Sie werden nach dem Laden gelöscht.`
  - GB values have one decimal and a decimal comma, such as `1,4`.
- Comments state intent in short real sentences and never join sentences with `;`. New public headers need Doxygen comments. Every new file starts with the three-line SPDX header. Unit tests are `<Name>.test.cpp`. Commits follow Conventional Commits and carry no Claude co-author or attribution line.
- Instrument new device and storage paths with permanent `LOG_TRACE_L1` lines (off by default), in the logger the file already uses.
- Use existing libraries before hand-written code: Boost.Scope's `scope_exit` for the camera clean-up, `std::filesystem::space` for free space.
- Load `qt-development-skills:qt-qml` for QML, `qt-development-skills:qt-ui-design` for the guest warning, and `qt-development-skills:qt-cpp-review` for the QtBridge changes.
- Refactorings found along the way go into `docs/superpowers/refactorings.md` and the closing report, not into the change.
- Run every build and test command inside the dev shell: `nix develop -c <command>`. Build in `build/gate` (configure once with `nix develop -c cmake --preset developer -B build/gate -DQT_QML_GENERATE_QMLLS_INI=OFF` if it is missing). Never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Build: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target <Target>)'`. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `nix develop -c ctest --test-dir build/gate -R '^<Target>' -j 18`. Do not set the `ulimit` around `ctest`.
  - Test targets this plan touches: `CoreTests`, `SessionsTests`, `StorageTests`, `GPhoto2Tests`, `GPhoto2VirtualCameraTests`, `FakeCameraTests`, `TestSupportTests`, `WebDavTests`, `SettingsTests`, `BoxTests`, `QtBridgeTests`, `AdminUiQmlTests`, `GuestUiQmlTests`. "All tests" means `nix develop -c ctest --test-dir build/gate -j 18` without `-R`.
  - A change to a shared interface (`PhotoStorage`, `CameraSettings`, `Camera`, `SessionContext`) is built with the whole tree (`cmake --build build/gate -j 2` without `--target`) before the commit, so no override elsewhere is left behind.
  - Sanitizers at the end (Task 11): `nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'`, and the same with `--preset asan`. Count the tests, because `stopOnFailure` hides the rest of a run. The flake check is `nix flake check -L --cores 2 --max-jobs 1`.

## Review Focus

1. A RAW+JPEG capture where `gp_camera_capture` returns the RAW's path and the JPEG only arrives as an event, possibly after `CAPTURE_COMPLETE`. A late file must never end up with the next shot. Tests in Task 4 (`captureFiles` with a scripted `CaptureIo`).
2. Two shots in the same second, or a name clash in `photos/`. The `_2` must go on both files or on neither. Test in Task 2.
3. A disk that fills while a session runs. The warning appears during the session, not only on the idle screen. Tests in Task 9 (Photobox during a session) and Task 10 (QML during a session).
4. The option is on, but the camera has no `capturetarget` or no card choice. The photos are still deleted, and the camera page says so. Tests in Task 5 and Task 8.
5. A camera saving RAW only. The capture fails with the message from Task 4, and the files are deleted, so the camera does not fill. Test in Task 4 (`captureFiles` with a scripted `CaptureIo`). `GPhoto2VirtualCameraTests` runs the real `LibGPhoto2Device` against libgphoto2's virtual camera, so it is the gate that a JPEG-only camera still ends its event wait correctly.

---

### Task 1: `CameraPhoto` through the capture path

No behaviour changes. The capture type changes, and every camera hands back a JPEG without a RAW.

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/CameraPhoto.hpp` (add it to the header file set in `Libs/Core/CMakeLists.txt`)
- Modify: `Libs/Core/Include/Pbox/Core/Camera.hpp` (`CaptureCompletions`, `CaptureSender`)
- Modify: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/Device.hpp` (`capturePhoto`), `Libs/Devices/GPhoto2/Source/LibGPhoto2Device.cpp` (wraps today's JPEG), `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp` and `Source/GPhoto2Camera.cpp` (`CaptureRequest::deliver`, `captureOldest`)
- Modify: `Libs/Devices/GPhoto2/Tests/FakeDevice.hpp`, `CameraRig.hpp`, `VirtualCamera.test.cpp`, `GPhoto2Camera.test.cpp`, `PhotoboxWithGPhoto2.test.cpp` (types only)
- Modify: `Libs/Devices/GPhoto2/Tests/Hardware.test.cpp:53-54` (`photo.jpeg.bytes()`). It is built only with `PHOTOBOX_HARDWARE_TESTS`, so no gate shows it broken.
- Modify: `Libs/Devices/FakeCamera/Source/FakeCamera.cpp`, `Libs/Devices/FakeCamera/Tests/FakeCamera.test.cpp:50`
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestCamera.hpp`, `Libs/TestSupport/Source/TestCamera.cpp`
- Modify: `Libs/Sessions/Include/Pbox/Sessions/ShotRunner.hpp`, `Libs/Sessions/Source/ShotRunner.cpp`, `Libs/Sessions/Source/SingleSession.cpp`, `Libs/Sessions/Source/CollageSession.cpp`
- Test: `Libs/TestSupport/Tests/` (the existing TestCamera tests, if any), `Libs/Sessions/Tests/CollageSession.test.cpp`

**Interfaces:**
- Produces, in `Pbox/Core/CameraPhoto.hpp`:
  ```cpp
  /// The RAW a camera saved next to its JPEG, kept for later editing.
  struct RawPhoto
  {
      EncodedImage bytes;
      /// The camera's own extension without the dot, as the camera wrote it, such as "CR3".
      std::string extension;
  };
  /// What one capture brings back. The JPEG is always there. The RAW only when the camera is set to RAW+JPEG.
  struct CameraPhoto
  {
      EncodedImage jpeg;
      std::optional<RawPhoto> raw;
  };
  ```
- Produces: `CaptureSender = ResultSender<CameraPhoto>`, and `CaptureCompletions` with `set_value_t(CameraPhoto)`.
- Produces: `GPhoto2::Device::capturePhoto()` returns `CameraPhoto`.
- Produces: `Detail::CaptureRequest::deliver(CameraPhoto photo) noexcept`.
- Produces: `Testing::Answer = std::variant<EncodedImage, CameraPhoto, std::exception_ptr>` in `FakeDevice.hpp`. A scripted `EncodedImage` capture becomes `CameraPhoto{.jpeg = it}`, so existing scripts stay valid. `Answer` also serves previews, and `capturePreview` takes only `EncodedImage` answers.
- Produces: `TestCamera::completeCapture(CameraPhoto photo)`, plus the existing `completeCapture(EncodedImage image)` kept as a convenience that forwards a JPEG without a RAW.
- Produces: `TakenShot::original` is a `CameraPhoto`. `ShotRunner` decodes only `original.jpeg`.

- [ ] **Step 1: Write the failing test** in `Libs/Sessions/Tests/CollageSession.test.cpp`, using the file's existing rig: `TEST_CASE("a shot's RAW reaches the session with its JPEG", "[collage]")`. Complete the capture with `CameraPhoto{.jpeg = solid({...}), .raw = RawPhoto{EncodedImage{<a few bytes>}, "CR3"}}`, using the file's `solid()` helper. Then `REQUIRE` that the collage still renders and that `TestStorage::kept` holds `shot-1`. The RAW is not kept until Task 3, so this test only proves that the type flows through. Extend it in Task 3.
- [ ] **Step 2: Build `SessionsTests`.** Expected: a compile error, because `completeCapture(CameraPhoto)` does not exist.
- [ ] **Step 3: Change the types along the path.** `SingleSession` and `CollageSession` pass `std::move(shot.original.jpeg)` to `keep` for now. `LibGPhoto2Device::capturePhoto` returns `CameraPhoto{.jpeg = <today's photo>}`. The late-photo log in `captureOldest` uses `photo->jpeg.bytes().size()`.
- [ ] **Step 4: Build everything and run all unit test targets.** Expected: all pass, with the same counts as before plus the new case.
- [ ] **Step 5: Commit.** Message: `refactor(core): let a capture bring back a CameraPhoto`.

### Task 2: Storage keeps a RAW next to its JPEG

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp` (`keep`)
- Modify: `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Libs/Storage/Source/EventStorage.cpp` (`keep`, `PendingKeep`, `write`, `freeName`, `queue`)
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestStorage.hpp`, `Libs/TestSupport/Source/TestStorage.cpp`
- Modify: `Libs/Core/Source/Photobox.cpp` (the one `storage->keep` call passes `std::nullopt` until Task 3)
- Modify, forwarding or ignoring the RAW: `Libs/Box/Tests/DeviceStatusBoard.test.cpp:27-33` (`CountingStorage`), `Libs/Box/Tests/FakeDevices.hpp:49-73` (`RecordingStorage`), `Libs/Core/Tests/Photobox.test.cpp:1205-1213` (`ElsewhereStorage`), and the direct calls at `Libs/Storage/Tests/EventStorage.test.cpp:91` and `:306`
- Test: `Libs/Storage/Tests/EventStorage.test.cpp`

**Interfaces:**
- Produces: `virtual KeepSender PhotoStorage::keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name) = 0;`. `KeptPhoto` is unchanged. It holds the JPEG and the JPEG's file only.
- Produces: `TestStorage` records `std::vector<std::optional<std::string>> raw_extensions` and `std::vector<std::vector<std::byte>> raw_bytes`, one entry per keep, in the order of `kept`.

- [ ] **Step 1: Write the failing tests** in `EventStorage.test.cpp`. Extend the `Rig::keep` helper with an optional RAW `(std::string_view content, std::string part = "photo", std::optional<std::pair<std::string, std::string>> raw = {})`, where the pair is the content and the extension.
  - `TEST_CASE("a RAW is written next to its JPEG", "[storage]")`: keep `"jpeg"` with the RAW `{"raw", "CR3"}`. `REQUIRE(contentOf(folder / "photos" / kFirstName) == bytesOf("jpeg"))` and `REQUIRE(contentOf(folder / "photos" / "2026-11-14_20-15-03_single_photo.CR3") == bytesOf("raw"))`.
  - `TEST_CASE("a name clash moves the JPEG and its RAW together", "[storage]")`: create `photos/2026-11-14_20-15-03_single_photo.CR3` by hand, then keep with a RAW. `REQUIRE` both `…_photo_2.jpg` and `…_photo_2.CR3` exist, and `…_photo.jpg` does not.
  - `TEST_CASE("every target gets the JPEG before its RAW", "[storage]")`: after one keep with a RAW, complete two uploads on `a`. Then `a->completed() == {"mein-event/2026-11-14_20-15-03_single_photo.jpg", "mein-event/2026-11-14_20-15-03_single_photo.CR3"}`, in that order. Uploads wait until `completeUpload()` (`TestTarget.hpp:40-46`).
  - `TEST_CASE("a RAW that cannot be written keeps the JPEG", "[storage]")`: before the keep, create a non-empty directory (with a file inside) at `photos/2026-11-14_20-15-03_single_photo.CR3.tmp`. `writeFileAtomically` then throws on the RAW (`Libs/Files/Source/AtomicFile.cpp:88-97`), and the free-stem check never looks at `.tmp` names. Require all of these:
    - `rig.file == "photos/" + kFirstName`
    - `…_photo.CR3` does not exist
    - `storage.savesFailing()` is false
    - each target's queue holds only the JPEG

  The `Rig::keep` helper returns the bytes and leaves the file in `rig.file` (`EventStorage.test.cpp:87-101`).
- [ ] **Step 2: Build `StorageTests` and run it.** Expected: a compile error on the new `keep` signature.
- [ ] **Step 3: Implement.**
  - `freeName` takes the extensions to check, `freeStem(folder, stem, extensions)`, and returns the first stem where no file with any of them exists.
  - `write` writes the JPEG, then the RAW. A RAW failure is `LOG_ERROR` and leaves `saves_failing_` as the JPEG set it.
  - `PendingKeep::run` queues the JPEG's file, then the RAW's.
  - `resend()` sorts the names, so `….CR3` goes before `….jpg` there. The spec accepts resend unchanged, so leave it and say so in a comment.
- [ ] **Step 4: Build the whole tree, then run `StorageTests`, `CoreTests`, `SessionsTests`, `BoxTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(storage): keep a photo's RAW next to its JPEG`.

### Task 3: Sessions keep the RAW

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/Session.hpp` (`SessionContext::keep`), `Libs/Core/Source/Photobox.cpp` (`SessionHost::keep`)
- Modify: `Libs/Sessions/Source/SingleSession.cpp`, `Libs/Sessions/Source/CollageSession.cpp` (`keepShot` takes the `CameraPhoto`, and the collage passes `std::nullopt`)
- Modify: the test session's `context_.keep` calls at `Libs/Core/Tests/Photobox.test.cpp:784` and `:793` pass `std::nullopt`
- Test: `Libs/Core/Tests/Photobox.test.cpp`, `Libs/Sessions/Tests/CollageSession.test.cpp`

**Interfaces:**
- Consumes: `PhotoStorage::keep(EncodedImage, std::optional<RawPhoto>, PhotoName)` from Task 2.
- Produces: `virtual stdexec::task<EncodedImage> SessionContext::keep(EncodedImage image, std::optional<RawPhoto> raw, std::string part) = 0;`. It still hands back the JPEG.

- [ ] **Step 1: Write the failing tests.**
  - In `CollageSession.test.cpp`, extend the Task 1 case: `REQUIRE(storage.raw_extensions == std::vector<std::optional<std::string>>{"CR3", std::nullopt, …})`. The first entry is `shot-1`. Use the case's own shot count, so `collage` comes last with `std::nullopt`.
  - In `Photobox.test.cpp`: `TEST_CASE("a single photo keeps its RAW", "[photobox]")`. A single session's capture completes with a RAW. Then `REQUIRE(storage.raw_extensions.front() == "CR3")` and `REQUIRE(storage.raw_bytes.front() == <the raw bytes>)`.
- [ ] **Step 2: Build `CoreTests` and `SessionsTests`.** Expected: a compile error or failing assertions.
- [ ] **Step 3: Pass the RAW through.** `SingleSession::present` calls `keep(std::move(shot.original.jpeg), std::move(shot.original.raw), "photo")`.
- [ ] **Step 4: Build the whole tree and run `CoreTests`, `SessionsTests`, `GPhoto2Tests`, `BoxTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(sessions): keep each shot's RAW with its JPEG`.

### Task 4: The device collects every file of a capture

The flow sits behind a small interface, so it can be tested without a camera. `LibGPhoto2Device` only implements that interface with the libgphoto2 calls.

**Files:**
- Create: `Libs/Devices/GPhoto2/Source/CaptureFiles.hpp`, `Libs/Devices/GPhoto2/Source/CaptureFiles.cpp` (add to `PRIVATE` sources)
- Create: `Libs/Devices/GPhoto2/Tests/CaptureFiles.test.cpp` (add to `GPhoto2Tests`, which already includes `Source`)
- Modify: `Libs/Devices/GPhoto2/Source/LibGPhoto2Device.cpp` (an `CaptureIo` implementation, and `capturePhoto` calls `captureFiles`)

**Interfaces:**
- Produces, in `Pbox::GPhoto2::Detail`:
  ```cpp
  /// Where a file lies on the camera.
  struct CameraFileRef { std::string folder; std::string name; bool operator==(const CameraFileRef &) const = default; };
  /// What one wait for a camera event brought.
  struct CameraEvent
  {
      enum class Kind : std::uint8_t { Timeout, FileAdded, CaptureComplete, Other };
      Kind kind{Kind::Timeout};
      /// Set for FileAdded.
      std::optional<CameraFileRef> file{};
  };
  /// The libgphoto2 calls one capture needs.
  class CaptureIo
  {
    public:
      // Rule of five deleted as in Device.hpp, virtual destructor.
      /// Takes the photo and names the file the camera reports. Throws Error.
      virtual CameraFileRef capture() = 0;
      /// Waits at most this long for the next event. Throws Error.
      virtual CameraEvent waitForEvent(std::chrono::milliseconds timeout) = 0;
      /// Throws Error.
      virtual EncodedImage download(const CameraFileRef &file) = 0;
      /// gphoto2's result code. Below 0 the file could not be removed.
      virtual int remove(const CameraFileRef &file) = 0;
      virtual std::chrono::steady_clock::time_point now() = 0;
  };
  /// How long a capture waits for its files.
  struct CaptureTiming
  {
      /// The longest wait for one event while this shot's JPEG is still missing.
      std::chrono::milliseconds wait_for_jpeg{1000};
      /// Once the JPEG is in, the capture ends after this long without an event. CaptureComplete does not end it.
      std::chrono::milliseconds quiet_after_jpeg{500};
      /// The longest time spent draining leftovers before the capture.
      std::chrono::milliseconds drain_budget{1000};
      /// The whole wait for files, from the end of capture().
      std::chrono::milliseconds budget{3000};
  };
  /// Takes one photo with every file it adds, and deletes them unless keep_photos. Throws Error.
  CameraPhoto captureFiles(CaptureIo &io, bool keep_photos, const CaptureTiming &timing = {});
  /// The extension without the dot, as written, when it is 1 to 8 ASCII letters or digits. Nothing otherwise.
  std::optional<std::string> extensionOf(std::string_view name);
  ```
- Produces: the error for a capture without a JPEG, `Error{"The camera saved no JPEG. Set it to JPEG or RAW+JPEG", GP_ERROR_NOT_SUPPORTED}`, so `deviceLost()` is false.

The flow of `captureFiles`, in this order:
1. **Drain.** Before `capture()`, call `waitForEvent(0ms)` until it answers `Timeout`, or until `quiet_after_jpeg` has passed since the drain started or since its last `FileAdded`, and never longer than `drain_budget`. Count by time, not by events, because many other events can queue up in front of a leftover file, and some cameras never stop reporting property changes. A `FileAdded` there arrived too late for the last shot. Log it as a warning, and `remove` it unless `keep_photos`. It is never part of this shot.
2. **Capture.** Call `capture()`. Right after it returns, install a `boost::scope::scope_exit` that removes every file collected for this shot unless `keep_photos`, and logs each failed remove as today. The returned file is the first one collected.
3. **Wait.** Collect each `FileAdded` once, because some cameras report the returned path again. Before this shot's JPEG is in, wait `wait_for_jpeg` per call and ignore `CaptureComplete`. Once it is in, end when `quiet_after_jpeg` has passed since the JPEG arrived or since the last `FileAdded`, whichever is later, whatever other events keep coming, and wait at most the rest of that window per call. `CaptureComplete` never ends the wait, because some cameras report the RAW after it. Property events (`Other`) never extend the wait, because a Canon keeps sending them. Always end when `budget` has passed. A throwing `waitForEvent` ends the wait with a warning and keeps what was collected. Write a `LOG_TRACE_L1` for every event, with the milliseconds since `capture()` returned, so the hand test can tune the times.
4. **Sort.** The first collected file whose extension is `jpg` or `jpeg` (any case) is the JPEG. The first other file with an `extensionOf` value is the RAW. Every other file is logged as a warning and only deleted.
5. **Download.** Without a JPEG, throw the error above. Download the JPEG and let a failure throw. Download the RAW in a `try`. A failure there is logged as a warning, and the result has no RAW.

Ruling: files are sorted by extension only. The spec also allows the MIME type, but `gp_file_get_mime_type` needs the download first, and every camera this targets names its files with an extension.

- [ ] **Step 1: Write the failing tests** in `CaptureFiles.test.cpp`, tagged `[gphoto2]`. Use a `ScriptedIo` in the test file: it has queues of drain events and wait events, records removes and downloads, can fail chosen downloads or waits, and moves `now()` on by each wait's timeout when it answers `Timeout`.
  - `"a JPEG alone is delivered and removed"`: returned `IMG_1.JPG` and no events. The result's JPEG has that file's bytes and no RAW. `removed == {IMG_1.JPG}`.
  - `"the RAW returned first still finds the late JPEG"`: returned `IMG_1.CR3`, then `FileAdded IMG_1.JPG`. JPEG and RAW are both set, the RAW's extension is `"CR3"`, and both are removed.
  - `"a JPEG after capture-complete is still found"`: returned `IMG_1.CR3`, then `CaptureComplete`, then `FileAdded IMG_1.JPG`. The JPEG is set.
  - `"a RAW after capture-complete is still found"`: returned `IMG_1.JPG`, then `CaptureComplete`, then `FileAdded IMG_1.CR3`. The RAW is set.
  - `"a leftover behind many other events is still drained"`: 30 drain events of kind `Other`, then `FileAdded IMG_0.CR3`, then returned `IMG_1.JPG`. There is no RAW, and `IMG_0.CR3` was removed before `capture()`.
  - `"a leftover from the last shot is not this shot's file"`: a drain event `FileAdded IMG_0.CR3`, then returned `IMG_1.JPG`. No RAW, and `IMG_0.CR3` was removed before `capture()` ran.
  - `"a RAW alone fails and its file is removed"`: returned `IMG_1.NEF` and only timeouts until the budget is used up. It throws `Error` with `GP_ERROR_NOT_SUPPORTED`, and `removed == {IMG_1.NEF}`.
  - `"a failed RAW download still delivers the JPEG"`: the RAW's download throws. The JPEG is set, there is no RAW, and both files are removed.
  - `"a failed JPEG download removes the files and throws"`.
  - `"kept photos are never removed"`: `keep_photos = true` with a drain leftover and a RAW+JPEG pair. `removed` stays empty.
  - `"a failing event wait keeps what was collected"`: returned `IMG_1.JPG`, then a throwing wait. The JPEG is delivered.
  - `"a path reported twice is collected once"`: returned `IMG_1.JPG`, then `FileAdded IMG_1.JPG`. One remove.
  - `"extensions are plain words"`: `extensionOf("IMG_1.CR3") == "CR3"`, `extensionOf("a.jpeg") == "jpeg"`, no value for `"noext"`, `"a.c r3"` and `"a.toolongext"`.
- [ ] **Step 2: Build `GPhoto2Tests`.** Expected: a compile error, because `CaptureFiles.hpp` is missing.
- [ ] **Step 3: Implement `CaptureFiles.cpp`, then make `LibGPhoto2Device::capturePhoto` a `CaptureIo` over `gp_camera_capture`, `gp_camera_wait_for_event` (free the event data the way libgphoto2 requires), `gp_camera_file_get` with `GP_FILE_TYPE_NORMAL`, and `gp_camera_file_delete`.** It calls `captureFiles(io, keep_photos_)`. `keep_photos_` is a `bool` member that stays `false` until Task 5.
- [ ] **Step 4: Build and run `GPhoto2Tests` and `GPhoto2VirtualCameraTests`.** Expected: all pass. `"a capture returns the JPEG from the camera folder"` still passes against the real libgphoto2, so a JPEG-only camera ends its wait.
- [ ] **Step 5: Commit.** Message: `feat(gphoto2): collect every file a capture adds`.

### Task 5: Keeping photos on the camera, in the camera layer

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/CameraSettings.hpp`
- Modify: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/Device.hpp`, `Source/LibGPhoto2Device.cpp`
- Modify: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp`, `Source/GPhoto2Camera.cpp` (`connect`, new `applyPhotoKeeping`)
- Modify: `Libs/Devices/GPhoto2/Tests/FakeDevice.hpp`
- Modify: `Libs/Devices/FakeCamera/Include/Pbox/Devices/FakeCamera.hpp`, `Source/FakeCamera.cpp`
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestCameraSettings.hpp` (and its source, if it has one), the `CameraSettings` double BoxTests and QtBridgeTests use
- Test: `Libs/Devices/GPhoto2/Tests/GPhoto2CameraSettings.test.cpp`

**Interfaces:**
- Produces, in `CameraSettings.hpp`:
  ```cpp
  /// Whether the camera's photos stay on its memory card after the box downloaded them.
  enum class PhotoKeeping : std::uint8_t { Off, OnCard, NotPossible };
  /// The box keeps the photos on the camera's card from now on, or deletes them again. Applied on every connect.
  virtual void setKeepPhotosOnCamera(bool keep) = 0;
  /// Off when not asked for. NotPossible once a connected camera could not be switched to its card. Safe from any thread.
  virtual PhotoKeeping photoKeeping() const = 0;
  ```
- Produces: `virtual void GPhoto2::Device::keepPhotos(bool keep) = 0;` "From now on captures leave their files on the camera." `FakeCameraScript` records it as `bool keeping{false}`.
- Produces: the widget name `"capturetarget"`. The card choice is the first choice that contains "card", case-insensitively.
- Produces, on `TestCameraSettings`: `std::optional<bool> keep_photos;` (the last value given to `setKeepPhotosOnCamera`) and `PhotoKeeping photo_keeping{PhotoKeeping::Off};` (what `photoKeeping()` answers).
- Produces: `FakeCamera` answers `OnCard` while asked to keep and `Off` otherwise. This is on purpose, so the developer-mode camera page never shows the note.

- [ ] **Step 1: Write the failing tests** in `GPhoto2CameraSettings.test.cpp`, with the `Rig` and a scripted `capturetarget` widget (`Choice`, choices `{"Internal RAM", "Memory card"}`):
  - `"keeping photos switches the camera to its card on connect"`: `setKeepPhotosOnCamera(true)` before the connect, then drive. `REQUIRE(script->writes` contains `{"capturetarget", "Memory card"})`, `REQUIRE(script->keeping)`, and `REQUIRE(camera.photoKeeping() == PhotoKeeping::OnCard)`.
  - `"keeping photos turned on while connected applies at once"`: connect first, then `setKeepPhotosOnCamera(true)` and drive. Same assertions.
  - `"a camera without a card target deletes its photos"`: no `capturetarget` widget. `REQUIRE_FALSE(script->keeping)` and `REQUIRE(camera.photoKeeping() == PhotoKeeping::NotPossible)`.
  - `"a camera without a card choice deletes its photos"`: choices `{"Internal RAM"}`. Same as above.
  - `"turning keeping off leaves the capture target alone"`: on, connect, drive. Count the `capturetarget` writes. Then turn it off and drive. `REQUIRE_FALSE(script->keeping)`, `photoKeeping() == Off`, and the count of `capturetarget` writes is unchanged.
- [ ] **Step 2: Build `GPhoto2Tests`.** Expected: a compile error, because the new calls are missing.
- [ ] **Step 3: Implement.**
  - `GPhoto2Camera` stores the wish in an `std::atomic_bool`. `setKeepPhotosOnCamera` hops to the camera thread like `setDesiredSettings`, and runs `applyPhotoKeeping()` when connected.
  - `connect()` runs `applyPhotoKeeping()` after `applyDesiredSettings()`.
  - The result goes into an `std::atomic<PhotoKeeping>`. A missing widget or card choice, or a failed write, logs one warning per connect and calls `device.keepPhotos(false)`.
  - `LibGPhoto2Device::keepPhotos` sets `keep_photos_`.
  - `FakeCamera` keeps the wish and answers `Off` or `OnCard`.
- [ ] **Step 4: Build the whole tree and run `GPhoto2Tests`, `FakeCameraTests`, `BoxTests`, `QtBridgeTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(gphoto2): keep photos on the camera's card when asked`.

### Task 6: WebDAV sends the right content type

**Files:**
- Modify: `Libs/Devices/WebDav/Source/WebDavTarget.cpp` (near line 169)
- Modify: `Libs/Devices/WebDav/Tests/FakeDav.hpp` (`DavRequest` gets `std::string content_type`, filled from `request[http::field::content_type]` near line 177)
- Test: `Libs/Devices/WebDav/Tests/WebDavTarget.test.cpp` (`TargetRig::upload` takes the local file name too, and the rig writes `x.CR3` next to `x.jpg`, near line 40)

**Interfaces:**
- Produces: a free function in the file's anonymous namespace, `std::string_view contentTypeFor(const std::filesystem::path &file)`. It returns `"image/jpeg"` for `.jpg`/`.jpeg` in any case, and `"application/octet-stream"` for anything else.

- [ ] **Step 1: Write the failing test** with the file's existing fake server: `TEST_CASE("a RAW is uploaded as plain bytes", "[webdav]")`. Upload the local `x.CR3`, then require that the PUT's `content_type == "application/octet-stream"`. In the same test, an upload of `x.jpg` still sends `"image/jpeg"`. The type follows the local file, whose extension matches the remote name in production.
- [ ] **Step 2: Run `WebDavTests`.** Expected: FAIL, because the type is always `image/jpeg`.
- [ ] **Step 3: Use `contentTypeFor(upload.file)`.**
- [ ] **Step 4: Run `WebDavTests`.** Expected: PASS.
- [ ] **Step 5: Commit.** Message: `fix(webdav): send RAW files as plain bytes`.

### Task 7: Box setting, controller wiring and the new timeout default

**Files:**
- Modify: `Libs/Settings/Include/Pbox/Settings/Settings.hpp` (`BoxSettings::keep_photos_on_camera`, `EventSettings::capture_timeout{15}`)
- Modify: `Libs/Box/Source/BoxController.cpp` (`giveCameraItsValues`, `devicesOf` near line 186, `applyBoxNow` near line 209)
- Modify: `Documentation/settings.md` (a row for `keep_photos_on_camera` in the box table near lines 33-44, and the 15 s default near line 229)
- Test: `Libs/Settings/Tests/Json.test.cpp`, `Libs/Box/Tests/BoxController.test.cpp`

**Interfaces:**
- Produces: `/// Leaves every photo on the camera's memory card too, as a second copy. bool keep_photos_on_camera{false};` in `BoxSettings`. The JSON key is `keep_photos_on_camera`. Reflection picks it up, so `Json.cpp` needs no change.
- Consumes: `CameraSettings::setKeepPhotosOnCamera` from Task 5.

- [ ] **Step 1: Write the failing tests.**
  - `Json.test.cpp`: `TEST_CASE("the box keeps photos on the camera when told", "[settings]")`. `parseBoxSettings(R"({"keep_photos_on_camera":true})")->keep_photos_on_camera` is true, the default box is false, and `toJson` of a box with `true` parses back to `true`.
  - `Json.test.cpp`: `TEST_CASE("an event waits 15 seconds for the camera by default", "[settings]")`. `REQUIRE(EventSettings{}.capture_timeout == 15s)`.
  - `BoxController.test.cpp`: `TEST_CASE("the camera hears whether to keep its photos", "[box]")`. A box.json with `keep_photos_on_camera: true`. After start, `camera_settings.keep_photos == true`. Applying a box draft that only changes the field to `false` gives `keep_photos == false`, and builds no new devices (use the file's existing count of device builds).
- [ ] **Step 2: Build and run `SettingsTests` and `BoxTests`.** Expected: FAIL.
- [ ] **Step 3: Add the field and the default.**
  - `giveCameraItsValues` also calls `setKeepPhotosOnCamera(store_.box().keep_photos_on_camera)`.
  - `devicesOf` clears `keep_photos_on_camera` in its copy, so the toggle alone does not rebuild storage, printer and uploads.
  - The branch of `applyBoxNow` that keeps the devices calls `giveCameraItsValues()`.
- [ ] **Step 4: Run `SettingsTests`, `BoxTests`, `CoreTests`, `SessionsTests`.** Expected: all pass, with no existing test changed.
- [ ] **Step 5: Commit.** Message: `feat(settings): keep photos on the camera and wait 15 s for a capture`.

### Task 8: The admin toggle, its note, and the capture timeout field

**Files:**
- Modify: `Libs/QtBridge/Include/Pbox/Ui/AdminBoxModel.hpp`, `Libs/QtBridge/Source/AdminBoxModel.cpp`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/CameraPageModel.hpp`, `Libs/QtBridge/Source/CameraPageModel.cpp`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/AdminEventModel.hpp`, `Libs/QtBridge/Source/AdminEventModel.cpp` (`captureTimeout`, like `nextShotTimeout`)
- Modify: `Libs/QtBridge/Source/AdminViewModel.cpp` (reads the camera page again once an apply ends, so the note follows the toggle)
- Modify: `Libs/AdminUi/CameraPage.qml`, `Libs/AdminUi/EventPage.qml`
- Modify: `Libs/AdminUi/Tests/tst_AdminOverlay.qml:43-70` (`keepPhotosOnCamera` in `stubAdmin.box`, `keepingFails` in `stubAdmin.camera`, `captureTimeout` in `stubAdmin.event`)
- Modify: the property-name pin in `Libs/QtBridge/Tests/AdminViewModel.test.cpp:813` (add the three names)
- Test: `Libs/QtBridge/Tests/AdminBoxModel.test.cpp`, `Libs/QtBridge/Tests/CameraPageModel.test.cpp`, the AdminEventModel tests, `Libs/AdminUi/Tests/tst_CameraPage.qml`, `Libs/AdminUi/Tests/tst_EventPage.qml`

**Interfaces:**
- Consumes: `BoxSettings::keep_photos_on_camera` (Task 7) and `CameraSettings::photoKeeping()` (Task 5).
- Produces: `Q_PROPERTY(bool keepPhotosOnCamera READ keepPhotosOnCamera WRITE setKeepPhotosOnCamera NOTIFY draftChanged FINAL)` on `AdminBoxModel`, edited in the draft like the other box fields.
- Produces: `Q_PROPERTY(bool keepingFails READ keepingFails NOTIFY stateChanged FINAL)` on `CameraPageModel`. It is true when `photoKeeping()` is `NotPossible`, and is read on every `refresh()` together with the settings.
- Produces: QML objects `objectName: "keepPhotosOnCamera"` (a `Switch` bound to `page.admin.box.keepPhotosOnCamera`) and `objectName: "keepingFails"` (a `FieldProblem` whose `text` is the note from Global Constraints while `page.camera.keepingFails`, and `""` otherwise, because `FieldProblem` shows itself by its text). Both sit between the refresh button and the settings list.
- Produces: `Q_PROPERTY(int captureTimeout …)` on `AdminEventModel` in seconds, and a `SpinBox` with `objectName: "captureTimeout"` and its `capture_timeoutProblem` row on `EventPage.qml`, built like `nextShotTimeout`. Saved events store `10`, so this is how an admin raises it. The spec promises it.

- [ ] **Step 1: Write the failing tests.**
  - `AdminBoxModel.test.cpp`: setting `keepPhotosOnCamera` to true makes `draft().keep_photos_on_camera` true and `changed(saved)` true. `reset(saved)` brings it back.
  - `CameraPageModel.test.cpp`: with `f.rig.camera_settings.photo_keeping = PhotoKeeping::NotPossible`, `keepingFails()` is true after `refresh()` and the reply. With `OnCard` it is false.
  - The AdminEventModel tests: `captureTimeout` reads the event's value and writes `capture_timeout` into the draft, as the `nextShotTimeout` tests do.
  - `tst_CameraPage.qml`: toggling `keepPhotosOnCamera` sets the fake box model's property. `keepingFails` shows only while the fake camera model says so.
  - `tst_EventPage.qml`: the `captureTimeout` spin box writes the fake event model's property.
- [ ] **Step 2: Run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: FAIL.
- [ ] **Step 3: Implement the properties and the QML.**
- [ ] **Step 4: Run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): toggle keeping photos on the camera and set the capture timeout`.

### Task 9: Free space from storage into the guest state

Storage measures and tells an observer. `Photobox` has no timer of its own, because `Photobox.test.cpp:258`, `:280` and `:945` require no pending timers on a running box.

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp`, `Libs/Core/Include/Pbox/Core/GuestState.hpp`
- Modify: `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Libs/Storage/Source/EventStorage.cpp`
- Modify: `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`
- Modify: `Libs/Box/Source/DeviceStatusBoard.cpp`, and `CountingStorage` in `Libs/Box/Tests/DeviceStatusBoard.test.cpp` (a settable `freeBytes`)
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestStorage.hpp`, `Libs/TestSupport/Source/TestStorage.cpp`
- Test: `Libs/Storage/Tests/EventStorage.test.cpp` (the `Rig` takes an options parameter for `measure_space`, near line 61), `Libs/Core/Tests/Photobox.test.cpp`, `Libs/Box/Tests/DeviceStatusBoard.test.cpp`

**Interfaces:**
- Produces, in `PhotoStorage.hpp`:
  ```cpp
  /// Below this many free bytes the guests are asked to tell the staff.
  inline constexpr std::uint64_t kLowSpaceBytes{2'000'000'000};
  /// Hears that freeBytes() or savesFailing() may have changed. Called on any thread.
  using SpaceObserver = std::move_only_function<void()>;
  /// The free bytes where the event folder lies, as last measured, or nothing before the first measurement. Safe from any thread.
  virtual std::optional<std::uint64_t> freeBytes() const { return std::nullopt; }
  /// Safe from any thread. A new observer is called once right away, so a disk that is already low is noticed. An empty
  /// observer stops the calls. Once this returns, the old observer is not called again.
  virtual void setSpaceObserver(SpaceObserver observer) {}
  ```
- Produces: `EventStorageOptions::space_check{30s}` and `EventStorageOptions::measure_space`, a `std::function<std::optional<std::uint64_t>(const std::filesystem::path &)>`. The default calls `std::filesystem::space(folder, error).available` and gives nothing on an error.
- Produces, in `EventStorage`:
  - It measures in `open()`, inside `PendingKeep::run` before `finish()` (so a check right after the keep sees the new value), and on a `space_check` loop in its scope.
  - The loop is a `stdexec::task`, which does not skip its next step on a stop. So it checks the stop token every round, or `shutDownTargets()`' `on_empty()` never completes.
  - It calls the observer, under the mutex that `setSpaceObserver` takes, when the value rounded down to 100 MB or `savesFailing()` changed.
- Produces, in `GuestState.hpp`:
  ```cpp
  /// Why guests are asked to tell the staff about the box's storage.
  struct SpaceWarning
  {
      /// The free bytes rounded down to 100 MB, when they are known.
      std::optional<std::uint64_t> free_bytes;
      /// The newest photo could not be saved.
      bool saves_failing{false};
      bool operator==(const SpaceWarning &) const = default;
  };
  ```
  and `std::optional<SpaceWarning> space_warning{};` in `GuestState`. It is set while `freeBytes() < kLowSpaceBytes` or `savesFailing()`.
- Produces, in `Photobox`:
  - A private `checkSpace()` on the core. It reads the storage, sets `state_.space_warning`, and publishes only on a change.
  - It runs after every keep in `SessionHost::keep`, and from the storage's observer, which spawns a hop to the core into `scope_`.
  - The observer is set in the constructor and in `attachDevices`, both on the core. It is cleared on the core too: before `detachDevices` hands the storage back, and in `shutdown()` through a hop to the core before it waits for the scope to empty, because `services_` is core-only.
  - While detached, the last warning stays.
- Produces: `TestStorage::setFreeBytes(std::optional<std::uint64_t>)`, which also calls the observer, and `TestStorage::savesFailing()`, which is true after `failWrites()`.
- Produces: `DeviceStatusBoard` adds an `"Event-Ordner"` row with `DeviceHealth::Error` and the detail `Speicher fast voll: noch 1,4 GB frei` while free space is below the limit and saves do not fail. Write the decimal comma explicitly, because `std::format("{:.1f}")` gives `1.4`. The saves-failing row stays as it is.

- [ ] **Step 1: Write the failing tests.**
  - `EventStorage.test.cpp`: `"free space is measured after a write"`. A `measure_space` that returns 5 GB, then 1 GB after a keep. `REQUIRE(storage.freeBytes() == 1'000'000'000)` once the keep has completed, and the observer was called.
  - `EventStorage.test.cpp`: `"free space is measured on a timer"`. Advance the manual thread by 30 s with a changed measurement, and `freeBytes()` follows.
  - `EventStorage.test.cpp`: `"a cleared space observer is not called"`, and `"a new space observer is called at once"`.
  - `Photobox.test.cpp`: `"a disk that is low at start warns at once"`. `setFreeBytes(1'000'000'000)` before the box is built, then drive without taking a photo. `REQUIRE(state.space_warning.has_value())`.
  - `Photobox.test.cpp`: `"guests see a warning when space runs low"`. `storage.setFreeBytes(1'500'000'000)` and drive. `REQUIRE(state.space_warning == SpaceWarning{.free_bytes = 1'500'000'000})`. Then 3 GB and drive, and `REQUIRE_FALSE(state.space_warning)`.
  - `Photobox.test.cpp`: `"the warning appears during a session after a keep"`. Start a single session with free space at 3 GB, set 1 GB without driving, then complete the capture. `REQUIRE(state.space_warning.has_value())` and `REQUIRE(state.screen != GuestScreen::Idle)`.
  - `Photobox.test.cpp`: `"failing saves warn guests"`. `failWrites()`, take a photo, then `REQUIRE(state.space_warning->saves_failing)`.
  - `DeviceStatusBoard.test.cpp`: `"low space shows in the event folder row"`. With 1.4 GB free, a row's detail is `"Speicher fast voll: noch 1,4 GB frei"`.
- [ ] **Step 2: Build the whole tree and run `StorageTests`, `CoreTests`, `BoxTests`.** Expected: FAIL.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Run `StorageTests`, `CoreTests`, `BoxTests`, `SessionsTests`, `QtBridgeTests`.** Expected: all pass. The existing `pendingTimers() == 0` checks and the shutdown tests still pass unchanged.
- [ ] **Step 5: Commit.** Message: `feat(storage): warn guests when the disk runs low`.

### Task 10: The guest screen shows the warning

**Files:**
- Modify: `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, `Libs/QtBridge/Source/GuestViewModel.cpp`
- Create: `Libs/GuestUi/SpaceWarning.qml` (add to the module's QML files)
- Modify: `Libs/GuestUi/GuestScreens.qml`, so the warning is part of every screen. `GuestWindow.qml:13` binds `Backend.guest`, so a test cannot give it a fake model.
- Modify: `stubGuest` in `Libs/GuestUi/Tests/tst_GuestFlow.qml`, and the property-name pin in `Libs/QtBridge/Tests/GuestViewModel.test.cpp:656`
- Test: `Libs/QtBridge/Tests/GuestViewModel.test.cpp`, `Libs/GuestUi/Tests/tst_GuestFlow.qml` (through its `screensComponent`)

**Interfaces:**
- Consumes: `GuestState::space_warning`, `TestStorage::setFreeBytes` (Task 9).
- Produces: on `GuestViewModel`, `Q_PROPERTY(bool spaceWarning … NOTIFY spaceWarningChanged)`, `Q_PROPERTY(double freeGigabytes …)` (free bytes / 1e9, or -1 when unknown) and `Q_PROPERTY(bool savesFailing …)`, all on one `spaceWarningChanged` signal.
- Produces: `SpaceWarning.qml` with `objectName: "spaceWarning"`.
  - It shows the saves-failing text when `savesFailing`. Otherwise it shows the low-space text, with `freeGigabytes` formatted with one decimal and a decimal comma. The texts are in Global Constraints.
  - It is hard to miss and uses the event theme's colours.
  - It never covers the photo, the session buttons, or the print and phone blocks.

- [ ] **Step 1: Write the failing tests.**
  - `GuestViewModel.test.cpp`: the fixture gets a `TestStorage` in its box devices. `setFreeBytes(1'400'000'000)` and drive. Then `spaceWarning()` is true, `freeGigabytes() == Approx(1.4)`, and `spaceWarningChanged` fired once. Setting the same value again emits nothing. 3 GB clears it.
  - `tst_GuestFlow.qml`:
    - With `stubGuest` at `spaceWarning: true, freeGigabytes: 1.4`, `findChild(screens, "spaceWarning").visible` is true and its text contains `"1,4 GB"`.
    - With `savesFailing: true`, it shows the saves-failing text.
    - With `spaceWarning: false`, it is hidden.
    - It is visible with `screen` at `Presentation` and at `Countdown` too.
- [ ] **Step 2: Run `QtBridgeTests` and `GuestUiQmlTests`.** Expected: FAIL.
- [ ] **Step 3: Implement the properties and the QML.** Check the look by eye with `QSG_RHI_BACKEND=opengl QT_QUICK_BACKEND=rhi` in a test render at 1280×720 on the idle screen and on the presentation screen.
- [ ] **Step 4: Run `QtBridgeTests` and `GuestUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(guest): show the low-space warning on every screen`.

### Task 11: Hardware case, notes and gates

**Files:**
- Modify: `Libs/Devices/GPhoto2/Tests/Hardware.test.cpp`
- Modify: `/home/nixos/.claude/projects/-home-nixos-photobox/memory/later-plan-notes.md` (close plan 12's deletion question and add this plan's hand tests)

- [ ] **Step 1: Add `TEST_CASE("a RAW+JPEG camera brings back both files", "[hardware]")`.** It skips unless `capturePhoto().raw` is set. Then `REQUIRE(readJpegSize(photo.jpeg.bytes()).width > 0)` and `REQUIRE_FALSE(photo.raw->extension.empty())`. Take five photos in a row, so a leftover file would show as busy or as a wrong pair.
- [ ] **Step 2: Run the full gates.** All tests, then the asan and tsan presets, then the flake check (commands in Global Constraints). Configure a scratch build with `-DPHOTOBOX_HARDWARE_TESTS=ON` once and build `GPhoto2HardwareTests`, so the hardware file compiles. Expected: green, with the counts recorded for the report.
- [ ] **Step 3: Write the hand tests into the memory note.** A real camera set to RAW+JPEG:
  - With the option off: both files are in `photos/` and on a WebDAV target, and the camera holds nothing afterwards.
  - With the option on (card target), five collage shots in a row: each shot's RAW has the same camera number as its JPEG, and the card holds every file.
  - The `LOG_TRACE_L1` event times from Task 4 decide whether `wait_for_jpeg`, `quiet_after_jpeg` and `budget` need tuning.
  - A nearly full stick shows the warning on the guest screen, also during a session.
- [ ] **Step 4: Commit.** Message: `test(gphoto2): check RAW+JPEG on a real camera`.
