# RAW+JPEG Captures Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A camera set to RAW+JPEG delivers both files. The JPEG drives everything guests see, and the RAW goes to the event folder and every upload target. An admin option keeps the photos on the camera's card. The guest screen warns when the box's disk gets low.

**Architecture:**
- **Capture result.** A new Core header `CameraPhoto.hpp` defines `RawPhoto` and `CameraPhoto`, and `Camera::capture()` completes with `CameraPhoto`.
- **Device.** The GPhoto2 device collects every file a capture adds and sorts them into JPEG and RAW. It deletes them unless photos stay on the camera.
- **Sessions and storage.** Sessions pass the RAW through `SessionContext::keep()`. `PhotoStorage::keep()` writes it next to its JPEG under the same stem and queues it after the JPEG.
- **Free space.** Storage measures free space and caches it. `Photobox` reads that value, and `GuestState`, `GuestViewModel` and the guest QML carry the warning.

**Tech Stack:** C++26 with GCC 16, stdexec (`stdexec::task`), libgphoto2, Boost.Scope, Qt 6.12 / QML, Catch2, Qt Quick Test, CMake.

**Spec:** `docs/superpowers/specs/2026-11-12-raw-plus-jpeg-design.md`

## Global Constraints

- A JPEG-only camera behaves as today. Existing test assertions do not change, except where a type changes from `EncodedImage` to `CameraPhoto`.
- A shot is never lost or failed because only its RAW could not be downloaded or written.
- A RAW and its JPEG always share one stem: `<stem>.jpg` and `<stem>.<EXT>`, with the extension as the camera wrote it (such as `CR3`).
- The shot preview, the collage, prints and the phone download only ever use the JPEG. The download server stays `.jpg`-only.
- The low-space limit is `2'000'000'000` bytes (decimal GB), a constant, not a setting. Free space is measured after every write and every 30 s.
- The default `capture_timeout` is 15 s in `EventSettings`, `PhotoboxConfig` and `SessionTimings`.
- German UI text:
  - Guest warning while low: `Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid.`
  - Guest warning while saves fail: `Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid.`
  - Admin toggle: `Fotos auf der Kamera behalten`
  - Admin note: `Diese Kamera kann die Fotos nicht auf ihrer Speicherkarte behalten. Sie werden nach dem Laden gelöscht.`
  - GB values have one decimal and a decimal comma, such as `1,4`.
- Comments state intent in short real sentences and never join sentences with `;`. New public headers need Doxygen comments. Every new file starts with the three-line SPDX header. Unit tests are `<Name>.test.cpp`. Commits follow Conventional Commits and carry no Claude co-author or attribution line.
- Instrument new device and storage paths with permanent `LOG_TRACE` lines (off by default), in the logger the file already uses.
- Use existing libraries before hand-written code: Boost.Scope's `scope_exit` for the camera clean-up, `std::filesystem::space` for free space.
- Load `qt-development-skills:qt-qml` for QML, `qt-development-skills:qt-ui-design` for the guest warning, and `qt-development-skills:qt-cpp-review` for the QtBridge changes.
- Refactorings found along the way go into `docs/superpowers/refactorings.md` and the closing report, not into the change.
- Run every build and test command inside the dev shell: `nix develop -c <command>`. Build in `build/gate` (configure once with `nix develop -c cmake --preset developer -B build/gate -DQT_QML_GENERATE_QMLLS_INI=OFF` if it is missing). Never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Build: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target <Target>)'`. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `nix develop -c ctest --test-dir build/gate -R '^<Target>' -j 18`. Do not set the `ulimit` around `ctest`.
  - Test targets: `CoreTests`, `SessionsTests`, `StorageTests`, `GPhoto2Tests`, `GPhoto2VirtualCameraTests`, `FakeCameraTests`, `TestSupportTests`, `WebDavTests`, `SettingsTests`, `BoxTests`, `QtBridgeTests`, `AdminUiQmlTests`, `GuestUiQmlTests`.
  - Sanitizers at the end (Task 11): `nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'`, and the same with `--preset asan`. Count the tests, because `stopOnFailure` hides the rest of a run. The flake check is `nix flake check -L --cores 2 --max-jobs 1`.

## Review Focus

1. A RAW+JPEG capture where `gp_camera_capture` returns the RAW's path and the JPEG only arrives as an event. The JPEG must be found. Test in Task 4 (`sortCapture` with the RAW first).
2. Two shots in the same second, or a name clash in `photos/`. The `_2` must go on both files or on neither. Test in Task 2.
3. A disk that fills while a session runs. The warning appears during the session, not only on the idle screen. Tests in Task 9 (Photobox during a session) and Task 10 (QML during a session).
4. The option is on, but the camera has no `capturetarget` or no card choice. The photos are still deleted, and the camera page says so. Tests in Task 5 and Task 8.
5. A camera saving RAW only. The capture fails with the message from Task 4, and the files are deleted, so the camera does not fill. Test in Task 4 (`sortCapture`). The delete before the throw comes from the `scope_exit` in Task 4 Step 3. No unit test reaches `LibGPhoto2Device`, so the reviewer checks it there, and the hand test in Task 11 confirms it.

---

### Task 1: `CameraPhoto` through the capture path

No behaviour changes. The capture type changes, and every camera hands back a JPEG without a RAW.

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/CameraPhoto.hpp` (add it to the header file set in `Libs/Core/CMakeLists.txt`)
- Modify: `Libs/Core/Include/Pbox/Core/Camera.hpp` (`CaptureCompletions`, `CaptureSender`)
- Modify: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/Device.hpp` (`capturePhoto`), `Libs/Devices/GPhoto2/Source/LibGPhoto2Device.cpp` (wraps today's JPEG), `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp` and `Source/GPhoto2Camera.cpp` (`CaptureRequest::deliver`, `captureOldest`)
- Modify: `Libs/Devices/GPhoto2/Tests/FakeDevice.hpp`, `CameraRig.hpp`, `VirtualCamera.test.cpp`, `GPhoto2Camera.test.cpp`, `PhotoboxWithGPhoto2.test.cpp` (types only)
- Modify: `Libs/Devices/FakeCamera/Source/FakeCamera.cpp`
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
- Produces: `Testing::Answer = std::variant<EncodedImage, CameraPhoto, std::exception_ptr>` in `FakeDevice.hpp`. A scripted `EncodedImage` capture becomes `CameraPhoto{.jpeg = it}`, so existing scripts stay valid.
- Produces: `TestCamera::completeCapture(CameraPhoto photo)`, plus the existing `completeCapture(EncodedImage image)` kept as a convenience that forwards a JPEG without a RAW.
- Produces: `TakenShot::original` is a `CameraPhoto`. `ShotRunner` decodes only `original.jpeg`.

- [ ] **Step 1: Write the failing test** in `Libs/Sessions/Tests/CollageSession.test.cpp`, using the file's existing rig: `TEST_CASE("a shot's RAW reaches the session with its JPEG", "[collage]")`. Complete the capture with `CameraPhoto{.jpeg = jpeg(...), .raw = RawPhoto{EncodedImage{bytesOf("raw")}, "CR3"}}`. Then `REQUIRE` that the collage still renders and that `TestStorage::kept` holds `shot-1`. The RAW is not kept until Task 3, so this test only proves that the type flows through. Extend it in Task 3.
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
- Test: `Libs/Storage/Tests/EventStorage.test.cpp`

**Interfaces:**
- Produces: `virtual KeepSender PhotoStorage::keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name) = 0;`. `KeptPhoto` is unchanged. It holds the JPEG and the JPEG's file only.
- Produces: `TestStorage` records `std::vector<std::optional<std::string>> raw_extensions` and `std::vector<std::vector<std::byte>> raw_bytes`, one entry per keep, in the order of `kept`.

- [ ] **Step 1: Write the failing tests** in `EventStorage.test.cpp`. Extend the `Rig::keep` helper with an optional RAW `(std::string_view content, std::string part = "photo", std::optional<std::pair<std::string, std::string>> raw = {})`, where the pair is the content and the extension.
  - `TEST_CASE("a RAW is written next to its JPEG", "[storage]")`: keep `"jpeg"` with the RAW `{"raw", "CR3"}`. `REQUIRE(contentOf(folder / "photos" / kFirstName) == bytesOf("jpeg"))` and `REQUIRE(contentOf(folder / "photos" / "2026-11-14_20-15-03_single_photo.CR3") == bytesOf("raw"))`.
  - `TEST_CASE("a name clash moves the JPEG and its RAW together", "[storage]")`: create `photos/2026-11-14_20-15-03_single_photo.CR3` by hand, then keep with a RAW. `REQUIRE` both `…_photo_2.jpg` and `…_photo_2.CR3` exist, and `…_photo.jpg` does not.
  - `TEST_CASE("every target gets the JPEG before its RAW", "[storage]")`: after one keep with a RAW, the uploads to target `a` are `photos/…_photo.jpg` and then `photos/…_photo.CR3`, in that order.
  - `TEST_CASE("a RAW that cannot be written keeps the JPEG", "[storage]")`: make the RAW's target path a directory before the keep. `REQUIRE(kept.file.has_value())`, `REQUIRE_FALSE(storage.savesFailing())`, and only the JPEG is queued.
- [ ] **Step 2: Build `StorageTests` and run it.** Expected: a compile error on the new `keep` signature.
- [ ] **Step 3: Implement.**
  - `freeName` takes the extensions to check, `freeStem(folder, stem, extensions)`, and returns the first stem where no file with any of them exists.
  - `write` writes the JPEG, then the RAW. A RAW failure is `LOG_ERROR` and leaves `saves_failing_` as the JPEG set it.
  - `PendingKeep::run` queues the JPEG's file, then the RAW's.
- [ ] **Step 4: Build and run `StorageTests`, `CoreTests`, `SessionsTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(storage): keep a photo's RAW next to its JPEG`.

### Task 3: Sessions keep the RAW

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/Session.hpp` (`SessionContext::keep`), `Libs/Core/Source/Photobox.cpp` (`SessionHost::keep`)
- Modify: `Libs/Sessions/Source/SingleSession.cpp`, `Libs/Sessions/Source/CollageSession.cpp` (`keepShot` takes the `CameraPhoto`, and the collage passes `std::nullopt`)
- Test: `Libs/Core/Tests/Photobox.test.cpp`, `Libs/Sessions/Tests/CollageSession.test.cpp`

**Interfaces:**
- Consumes: `PhotoStorage::keep(EncodedImage, std::optional<RawPhoto>, PhotoName)` from Task 2.
- Produces: `virtual stdexec::task<EncodedImage> SessionContext::keep(EncodedImage image, std::optional<RawPhoto> raw, std::string part) = 0;`. It still hands back the JPEG.

- [ ] **Step 1: Write the failing tests.**
  - In `CollageSession.test.cpp`, extend the Task 1 case: `REQUIRE(storage.raw_extensions == std::vector<std::optional<std::string>>{"CR3", std::nullopt, …})`. The first entry is `shot-1`. Use the case's own shot count, so `collage` comes last with `std::nullopt`.
  - In `Photobox.test.cpp`: `TEST_CASE("a single photo keeps its RAW", "[photobox]")`. A single session's capture completes with a RAW. Then `REQUIRE(storage.raw_extensions.front() == "CR3")` and `REQUIRE(storage.raw_bytes.front() == <the raw bytes>)`.
- [ ] **Step 2: Build `CoreTests` and `SessionsTests`.** Expected: a compile error or failing assertions.
- [ ] **Step 3: Pass the RAW through.** `SingleSession::present` calls `keep(std::move(shot.original.jpeg), std::move(shot.original.raw), "photo")`.
- [ ] **Step 4: Build and run `CoreTests`, `SessionsTests`, `GPhoto2Tests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(sessions): keep each shot's RAW with its JPEG`.

### Task 4: The device collects every file of a capture

**Files:**
- Create: `Libs/Devices/GPhoto2/Source/CaptureFiles.hpp`, `Libs/Devices/GPhoto2/Source/CaptureFiles.cpp` (add to `PRIVATE` sources)
- Create: `Libs/Devices/GPhoto2/Tests/CaptureFiles.test.cpp` (add to `GPhoto2Tests`)
- Modify: `Libs/Devices/GPhoto2/Source/LibGPhoto2Device.cpp` (`capturePhoto`)

**Interfaces:**
- Produces, in `Pbox::GPhoto2::Detail`:
  ```cpp
  /// Where a file lies on the camera.
  struct CameraFileRef { std::string folder; std::string name; bool operator==(const CameraFileRef &) const = default; };
  /// The files of one capture, sorted. More than one JPEG and one RAW end up in extra.
  struct CaptureFiles { std::optional<CameraFileRef> jpeg; std::optional<CameraFileRef> raw; std::vector<CameraFileRef> extra; };
  /// Sorts by extension. ".jpg" and ".jpeg" in any case are JPEGs, everything else is a RAW. The first of each kind wins.
  CaptureFiles sortCapture(std::span<const CameraFileRef> files);
  /// The extension without the dot, as written. Empty when the name has none.
  std::string extensionOf(std::string_view name);
  /// Adds the file unless it is already listed, because some cameras report the returned path again.
  void addUnique(std::vector<CameraFileRef> &files, CameraFileRef file);
  ```
- Produces: the message of the error for a capture without a JPEG, `"The camera saved no JPEG. Set it to JPEG or RAW+JPEG"`, thrown as `Error{…, GP_ERROR_NOT_SUPPORTED}`, so `deviceLost()` is false.

- [ ] **Step 1: Write the failing tests** in `CaptureFiles.test.cpp`, tagged `[gphoto2]`:
  - `"a JPEG alone is the JPEG"`: `sortCapture({{"/a", "IMG_1.JPG"}})` gives `jpeg == CameraFileRef{"/a", "IMG_1.JPG"}`, no `raw`, and empty `extra`.
  - `"the RAW first still finds the JPEG"`: `{{"/a","IMG_1.CR3"},{"/a","IMG_1.JPG"}}` gives `jpeg->name == "IMG_1.JPG"` and `raw->name == "IMG_1.CR3"`.
  - `"a RAW alone has no JPEG"`: `{{"/a","IMG_1.NEF"}}` gives `not jpeg` and `raw->name == "IMG_1.NEF"`.
  - `"more files than a pair end up in extra"`: `{JPG, CR3, JPG2}` gives `extra.size() == 1`.
  - `"extensions keep their case"`: `extensionOf("IMG_1.CR3") == "CR3"`, `extensionOf("a.jpeg") == "jpeg"`, `extensionOf("noext") == ""`.
  - `"a path reported twice is listed once"`: `addUnique` twice with the same ref leaves size 1.
- [ ] **Step 2: Build `GPhoto2Tests`.** Expected: a compile error, because `CaptureFiles.hpp` is missing.
- [ ] **Step 3: Implement `CaptureFiles.cpp`, then rewrite `LibGPhoto2Device::capturePhoto`:**
  1. `gp_camera_capture`, then `addUnique` the returned path.
  2. Loop `gp_camera_wait_for_event` with `kEventWait = 250ms` per call. `addUnique` each `GP_EVENT_FILE_ADDED`, and free event data the way libgphoto2 requires. Stop on `GP_EVENT_CAPTURE_COMPLETE`, on `GP_EVENT_TIMEOUT`, or after `kEventBudget = 3s` in total.
  3. Install a `boost::scope::scope_exit` that deletes every collected file unless `keep_photos_` is set. It logs failed deletes as today. The clean-up then also runs when a download or the no-JPEG check throws.
  4. `sortCapture`. Without a JPEG, throw the error above. Log every `extra` file as a warning.
  5. Download the JPEG with `check`, so a failure throws as today. Download the RAW in a `try`. A failure there is a `LOG_WARNING`, and the result has no RAW.

  `keep_photos_` is a `bool` member that stays `false` until Task 5.
- [ ] **Step 4: Build and run `GPhoto2Tests` and `GPhoto2VirtualCameraTests`.** Expected: all pass. `"a capture returns the JPEG from the camera folder"` still passes, so a JPEG-only camera is unchanged.
- [ ] **Step 5: Commit.** Message: `feat(gphoto2): collect every file a capture adds`.

### Task 5: Keeping photos on the camera, in the camera layer

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/CameraSettings.hpp`
- Modify: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/Device.hpp`, `Source/LibGPhoto2Device.cpp`
- Modify: `Libs/Devices/GPhoto2/Include/Pbox/Devices/GPhoto2/GPhoto2Camera.hpp`, `Source/GPhoto2Camera.cpp` (`connect`, new `applyPhotoKeeping`)
- Modify: `Libs/Devices/GPhoto2/Tests/FakeDevice.hpp`
- Modify: `Libs/Devices/FakeCamera/Include/Pbox/Devices/FakeCamera.hpp`, `Source/FakeCamera.cpp`
- Modify: every other `CameraSettings` implementation the build finds (test doubles in `Libs/Box/Tests/FakeDevices.hpp`, `Libs/QtBridge/Tests/AdminRig.hpp` and others)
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

- [ ] **Step 1: Write the failing tests** in `GPhoto2CameraSettings.test.cpp`, with the `Rig` and a scripted `capturetarget` widget (`Choice`, choices `{"Internal RAM", "Memory card"}`):
  - `"keeping photos switches the camera to its card on connect"`: `setKeepPhotosOnCamera(true)` before the connect, then drive. `REQUIRE(script->writes` contains `{"capturetarget", "Memory card"})`, `REQUIRE(script->keeping)`, and `REQUIRE(camera.photoKeeping() == PhotoKeeping::OnCard)`.
  - `"keeping photos turned on while connected applies at once"`: connect first, then `setKeepPhotosOnCamera(true)` and drive. Same assertions.
  - `"a camera without a card target deletes its photos"`: no `capturetarget` widget. `REQUIRE_FALSE(script->keeping)` and `REQUIRE(camera.photoKeeping() == PhotoKeeping::NotPossible)`.
  - `"a camera without a card choice deletes its photos"`: choices `{"Internal RAM"}`. Same as above.
  - `"turning keeping off leaves the capture target alone"`: on, then off. `REQUIRE_FALSE(script->keeping)`, `photoKeeping() == Off`, and no second `capturetarget` write.
- [ ] **Step 2: Build `GPhoto2Tests`.** Expected: a compile error, because the new calls are missing.
- [ ] **Step 3: Implement.**
  - `GPhoto2Camera` stores the wish in an `std::atomic_bool`. `setKeepPhotosOnCamera` hops to the camera thread like `setDesiredSettings`, and runs `applyPhotoKeeping()` when connected.
  - `connect()` runs `applyPhotoKeeping()` after `applyDesiredSettings()`.
  - The result goes into an `std::atomic<PhotoKeeping>`. A missing widget or card choice, or a failed write, logs one warning per connect and calls `device.keepPhotos(false)`.
  - `LibGPhoto2Device::keepPhotos` sets `keep_photos_`.
  - `FakeCamera` keeps the wish and answers `Off` or `OnCard`.
- [ ] **Step 4: Build everything and run `GPhoto2Tests`, `FakeCameraTests`, `BoxTests`, `QtBridgeTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(gphoto2): keep photos on the camera's card when asked`.

### Task 6: WebDAV sends the right content type

**Files:**
- Modify: `Libs/Devices/WebDav/Source/WebDavTarget.cpp` (near line 169)
- Test: `Libs/Devices/WebDav/Tests/` (the existing WebDavTarget test file)

**Interfaces:**
- Produces: a free function in the file's anonymous namespace, `std::string_view contentTypeFor(const std::filesystem::path &file)`. It returns `"image/jpeg"` for `.jpg`/`.jpeg` in any case, and `"application/octet-stream"` for anything else.

- [ ] **Step 1: Write the failing test** with the file's existing fake server: `TEST_CASE("a RAW is uploaded as plain bytes", "[webdav]")`. Upload `photos/x.CR3`, then `REQUIRE(request[http::field::content_type] == "application/octet-stream")`. Also assert that a `.jpg` in the same test still sends `"image/jpeg"`.
- [ ] **Step 2: Run `WebDavTests`.** Expected: FAIL, because the type is always `image/jpeg`.
- [ ] **Step 3: Use `contentTypeFor(upload.file)`.**
- [ ] **Step 4: Run `WebDavTests`.** Expected: PASS.
- [ ] **Step 5: Commit.** Message: `fix(webdav): send RAW files as plain bytes`.

### Task 7: Box setting, controller wiring and the new timeout default

**Files:**
- Modify: `Libs/Settings/Include/Pbox/Settings/Settings.hpp` (`BoxSettings::keep_photos_on_camera`, `EventSettings::capture_timeout{15}`)
- Modify: `Libs/Core/Include/Pbox/Core/Photobox.hpp:42` and `Libs/Core/Include/Pbox/Core/Session.hpp:29` (`capture_timeout{15}`)
- Modify: `Libs/Box/Source/BoxController.cpp` (`giveCameraItsValues`)
- Test: `Libs/Settings/Tests/Json.test.cpp`, `Libs/Box/Tests/BoxController.test.cpp`

**Interfaces:**
- Produces: `/// Leaves every photo on the camera's memory card too, as a second copy. bool keep_photos_on_camera{false};` in `BoxSettings`. The JSON key is `keep_photos_on_camera`. Reflection picks it up, so `Json.cpp` needs no change.
- Consumes: `CameraSettings::setKeepPhotosOnCamera` from Task 5.

- [ ] **Step 1: Write the failing tests.**
  - `Json.test.cpp`: `TEST_CASE("the box keeps photos on the camera when told", "[settings]")`. `parseBoxSettings(R"({"keep_photos_on_camera":true})")->keep_photos_on_camera` is true, and the default box is false.
  - `Json.test.cpp`: `TEST_CASE("an event waits 15 seconds for the camera by default", "[settings]")`. `REQUIRE(EventSettings{}.capture_timeout == 15s)`.
  - `BoxController.test.cpp`: `TEST_CASE("the camera hears whether to keep its photos", "[box]")`. A box.json with `keep_photos_on_camera: true`. After start, the fake `CameraSettings` recorded `true`. After applying a box draft with `false`, it recorded `false`.
- [ ] **Step 2: Build and run `SettingsTests` and `BoxTests`.** Expected: FAIL.
- [ ] **Step 3: Add the field and the defaults.** `giveCameraItsValues` also calls `setKeepPhotosOnCamera(store_.box().keep_photos_on_camera)`.
- [ ] **Step 4: Run `SettingsTests`, `BoxTests`, `CoreTests`, `SessionsTests`.** Expected: all pass. Update any test that asserted the 10 s default to 15 s, and note each in the commit body.
- [ ] **Step 5: Commit.** Message: `feat(settings): keep photos on the camera and wait 15 s for a capture`.

### Task 8: The admin toggle and its note

**Files:**
- Modify: `Libs/QtBridge/Include/Pbox/Ui/AdminBoxModel.hpp`, `Libs/QtBridge/Source/AdminBoxModel.cpp`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/CameraPageModel.hpp`, `Libs/QtBridge/Source/CameraPageModel.cpp`
- Modify: `Libs/AdminUi/CameraPage.qml`
- Test: `Libs/QtBridge/Tests/AdminBoxModel.test.cpp`, `Libs/QtBridge/Tests/CameraPageModel.test.cpp`, `Libs/AdminUi/Tests/tst_CameraPage.qml`

**Interfaces:**
- Consumes: `BoxSettings::keep_photos_on_camera` (Task 7) and `CameraSettings::photoKeeping()` (Task 5).
- Produces: `Q_PROPERTY(bool keepPhotosOnCamera READ keepPhotosOnCamera WRITE setKeepPhotosOnCamera NOTIFY draftChanged FINAL)` on `AdminBoxModel`, edited in the draft like the other box fields.
- Produces: `Q_PROPERTY(bool keepingFails READ keepingFails NOTIFY stateChanged FINAL)` on `CameraPageModel`. It is true when `photoKeeping()` is `NotPossible`, and is read on every `refresh()` together with the settings.
- Produces: QML objects `objectName: "keepPhotosOnCamera"` (a `Switch` bound to `page.admin.box.keepPhotosOnCamera`) and `objectName: "keepingFails"` (a `FieldProblem` with the note from Global Constraints, visible while `page.camera.keepingFails`). Both sit between the refresh button and the settings list.

- [ ] **Step 1: Write the failing tests.**
  - `AdminBoxModel.test.cpp`: setting `keepPhotosOnCamera` to true makes `draft().keep_photos_on_camera` true and `changed(saved)` true. `reset(saved)` brings it back.
  - `CameraPageModel.test.cpp`: with a fake camera that answers `NotPossible`, `keepingFails()` is true after `refresh()` and the reply. With `OnCard` it is false.
  - `tst_CameraPage.qml`: toggling `keepPhotosOnCamera` sets the fake box model's property. `keepingFails` is visible only while the fake camera model says so.
- [ ] **Step 2: Run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: FAIL.
- [ ] **Step 3: Implement the properties and the QML.**
- [ ] **Step 4: Run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): toggle keeping photos on the camera`.

### Task 9: Free space from storage into the guest state

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp`, `Libs/Core/Include/Pbox/Core/GuestState.hpp`
- Modify: `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Libs/Storage/Source/EventStorage.cpp`
- Modify: `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`
- Modify: `Libs/Box/Source/DeviceStatusBoard.cpp`
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestStorage.hpp`, `Libs/TestSupport/Source/TestStorage.cpp`
- Test: `Libs/Storage/Tests/EventStorage.test.cpp`, `Libs/Core/Tests/Photobox.test.cpp`, `Libs/Box/Tests/DeviceStatusBoard.test.cpp`

**Interfaces:**
- Produces, in `PhotoStorage.hpp`:
  ```cpp
  /// Below this many free bytes the guests are asked to tell the staff.
  inline constexpr std::uint64_t kLowSpaceBytes{2'000'000'000};
  /// The free bytes where the event folder lies, as last measured, or nothing before the first measurement. Safe from any thread.
  virtual std::optional<std::uint64_t> freeBytes() const { return std::nullopt; }
  ```
- Produces: `EventStorageOptions::space_check{30s}` and `EventStorageOptions::measure_space`, a `std::function<std::optional<std::uint64_t>(const std::filesystem::path &)>`. The default calls `std::filesystem::space(folder, error).available` and gives nothing on an error. Storage measures in `open()`, after every `write`, and on a `space_check` timer in its scope.
- Produces, in `GuestState.hpp`:
  ```cpp
  /// Why guests are asked to tell the staff about the box's storage.
  struct SpaceWarning
  {
      /// The free bytes, when they are known.
      std::optional<std::uint64_t> free_bytes;
      /// The newest photo could not be saved.
      bool saves_failing{false};
      bool operator==(const SpaceWarning &) const = default;
  };
  ```
  and `std::optional<SpaceWarning> space_warning{};` in `GuestState`. It is set while `freeBytes() < kLowSpaceBytes` or `savesFailing()`.
- Produces: `Photobox` checks the storage on the core after every keep completes and every 30 s (`PhotoboxConfig` gets no field, use a constant `kSpaceCheck{30s}`), and publishes only on a change. While devices are detached it keeps the last warning.
- Produces: `TestStorage::setFreeBytes(std::optional<std::uint64_t>)`.
- Produces: `DeviceStatusBoard` adds an `"Event-Ordner"` row with `DeviceHealth::Error` and the detail `Speicher fast voll: noch 1,4 GB frei` while free space is below the limit and saves do not fail. The saves-failing row stays as it is.

- [ ] **Step 1: Write the failing tests.**
  - `EventStorage.test.cpp`: `"free space is measured after a write"`. A `measure_space` that returns 5 GB, then after a keep 1 GB. `REQUIRE(storage.freeBytes() == 1'000'000'000)`.
  - `EventStorage.test.cpp`: `"free space is measured on a timer"`. Advance the manual thread by 30 s with a changed measurement, and `freeBytes()` follows.
  - `Photobox.test.cpp`: `"guests see a warning when space runs low"`. `setFreeBytes(1'500'000'000)`, advance 30 s, then `REQUIRE(state.space_warning == SpaceWarning{.free_bytes = 1'500'000'000})`. Back to 3 GB, advance, then `REQUIRE_FALSE(state.space_warning)`.
  - `Photobox.test.cpp`: `"the warning appears during a session after a keep"`. Start a single session with free space at 3 GB, drop it to 1 GB, complete the capture. Before advancing any timer, `REQUIRE(state.space_warning.has_value())` and `REQUIRE(state.screen != GuestScreen::Idle)`.
  - `Photobox.test.cpp`: `"failing saves warn guests"`. `failWrites()`, keep, then `REQUIRE(state.space_warning->saves_failing)`.
  - `DeviceStatusBoard.test.cpp`: `"low space shows in the event folder row"`. Free 1.4 GB gives a row whose detail is `"Speicher fast voll: noch 1,4 GB frei"`.
- [ ] **Step 2: Run `StorageTests`, `CoreTests`, `BoxTests`.** Expected: FAIL.
- [ ] **Step 3: Implement as in Interfaces.** The 30 s loop in `Photobox` lives in its `scope_` and ends on shutdown's stop. It must not keep `shutdown()` waiting.
- [ ] **Step 4: Run `StorageTests`, `CoreTests`, `BoxTests`, `SessionsTests`.** Expected: all pass. The existing Photobox shutdown tests still finish.
- [ ] **Step 5: Commit.** Message: `feat(storage): warn guests when the disk runs low`.

### Task 10: The guest screen shows the warning

**Files:**
- Modify: `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, `Libs/QtBridge/Source/GuestViewModel.cpp`
- Create: `Libs/GuestUi/SpaceWarning.qml` (add to the module's QML files)
- Modify: `Libs/GuestUi/GuestWindow.qml` or `GuestScreens.qml`, wherever the warning stays visible on every screen
- Test: `Libs/QtBridge/Tests/GuestViewModel.test.cpp`, `Libs/GuestUi/Tests/tst_GuestFlow.qml` or a new `tst_SpaceWarning.qml`

**Interfaces:**
- Consumes: `GuestState::space_warning` from Task 9.
- Produces: on `GuestViewModel`, `Q_PROPERTY(bool spaceWarning … NOTIFY spaceWarningChanged)`, `Q_PROPERTY(double freeGigabytes …)` (free bytes / 1e9, or -1 when unknown) and `Q_PROPERTY(bool savesFailing …)`, all on one `spaceWarningChanged` signal.
- Produces: `SpaceWarning.qml` with `objectName: "spaceWarning"`. It shows the saves-failing text when `savesFailing`, and otherwise the low-space text with `freeGigabytes` formatted with one decimal and a decimal comma. The texts are in Global Constraints. It is hard to miss, uses the event theme's colours, and never covers the photo, the session buttons or the print and phone blocks.

- [ ] **Step 1: Write the failing tests.**
  - `GuestViewModel.test.cpp`: a published state with `space_warning = {1'400'000'000, false}` gives `spaceWarning()`, `freeGigabytes() == Approx(1.4)` and one `spaceWarningChanged`. Publishing the same state again emits nothing.
  - QML: with the fake guest model at `spaceWarning: true, freeGigabytes: 1.4`, `findChild(window, "spaceWarning").visible` is true and its text contains `"1,4 GB"`. With `savesFailing: true` the text is the saves-failing one. The same holds with `screen` set to `Presentation` and to `Countdown`.
- [ ] **Step 2: Run `QtBridgeTests` and `GuestUiQmlTests`.** Expected: FAIL.
- [ ] **Step 3: Implement the properties and the QML.** Check the look by eye with `QSG_RHI_BACKEND=opengl QT_QUICK_BACKEND=rhi` in a test render at 1280×720 on the idle screen and on the presentation screen.
- [ ] **Step 4: Run `QtBridgeTests` and `GuestUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(guest): show the low-space warning on every screen`.

### Task 11: Hardware case, notes and gates

**Files:**
- Modify: `Libs/Devices/GPhoto2/Tests/Hardware.test.cpp`
- Modify: `/home/nixos/.claude/projects/-home-nixos-photobox/memory/later-plan-notes.md` (close plan 12's deletion question and add this plan's hand tests)

- [ ] **Step 1: Add `TEST_CASE("a RAW+JPEG camera brings back both files", "[hardware]")`.** It skips unless `capturePhoto().raw` is set. Then `REQUIRE(readJpegSize(photo.jpeg.bytes()))` and `REQUIRE_FALSE(photo.raw->extension.empty())`. Take two photos in a row, so a leftover file would show as busy.
- [ ] **Step 2: Run the full gates.** Run all unit targets, then the asan and tsan presets, then the flake check (commands in Global Constraints). Expected: green, with the counts recorded for the report.
- [ ] **Step 3: Write the hand tests into the memory note.** A real camera set to RAW+JPEG, with the option on and off:
  - Both files are in `photos/` and on a WebDAV target.
  - The card holds the files only with the option on.
  - Several collage shots in a row run without a busy hang.
  - A nearly full stick shows the warning on the guest screen.
- [ ] **Step 4: Commit.** Message: `test(gphoto2): check RAW+JPEG on a real camera`.
