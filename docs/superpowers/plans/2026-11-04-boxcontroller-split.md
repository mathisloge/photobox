# BoxController Split Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Move the status rows, the font record and the admin's requests out of `BoxController`, so it only handles settings changes and device rebuilds, and each admin model depends only on what it uses.

**Architecture:** Three concrete classes join `Libs/Box`: `DeviceStatusBoard`, `EventFonts` and `AdminRequests`. `BoxController` owns them and hands them out through `deviceStatus()` and `adminRequests()`. Its forwarding methods go, so tests and models call the new classes. Existing test assertions stay as they are and pin the behaviour.

**Tech Stack:** C++26 with GCC 16, stdexec, Qt 6.12, Catch2, CMake.

**Spec:** `docs/superpowers/specs/2026-11-04-boxcontroller-split-design.md`

## Global Constraints

- No behaviour change visible to guests or the admin. The one accepted difference: a request queued but not started when shutdown begins completes stopped instead of running first.
- No QML changes. No Q_PROPERTY or Q_INVOKABLE of a model changes.
- `AdminViewModel`'s constructor keeps taking `BoxController &`. `Backend`, `main.cpp`, `BoxControllerOptions` and `ControllerRig` do not change.
- Everything new lives in `Libs/Box`. No Qt in `Libs/Box`.
- Existing test assertions do not change. Only what they call does.
- Unit tests are `<Name>.test.cpp`. A comment or test name does not mention a plan number.
- Comments state intent in short real sentences and never join sentences with `;`. New public headers need Doxygen comments, because Doxygen warnings fail the flake check.
- Every new file starts with the project's three-line SPDX header.
- Conventional Commits with no Claude co-author or attribution line.
- Build in `build/gate`, never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Configure: `cmake --preset developer -B build/gate -DQT_QML_GENERATE_QMLLS_INI=OFF`
  - Build: `(ulimit -v 7000000; cmake --build build/gate -j 2)`, adding `--target <Name>` for one target. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `ctest --test-dir build/gate -j 18`. Do not set the `ulimit` around `ctest`.

## Review Focus

1. The app quits while the admin's printer list is still queued: the quit must not hang on a model's `sync_wait`, and the model must show no error. Test in Task 3.
2. The status page refreshes while a device rebuild destroys the old storage: nothing may read the stopped storage. Threaded test in Task 1.
3. The first devices fail to build at start: the controller's constructor throws and the program does not terminate. Test in Task 3.
4. The event is switched between the admin picking a file and the copy running: the copy goes to the event that is current when it runs. Test in Task 3.
5. A health report arrives late, after a rebuild, after `forget()` or after the observer was cleared: it changes no row and notifies nobody. Tests in Task 1.

---

### Task 1: DeviceStatusBoard

**Files:**
- Create: `Libs/Box/Include/Pbox/Box/DeviceStatusBoard.hpp`, `Libs/Box/Source/DeviceStatusBoard.cpp`
- Test: `Libs/Box/Tests/DeviceStatusBoard.test.cpp`
- Modify: `Libs/Box/CMakeLists.txt`
- Modify: `Libs/Box/Include/Pbox/Box/BoxController.hpp`, `Libs/Box/Source/BoxController.cpp`
- Modify: `Libs/Box/Tests/BoxController.test.cpp`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/StorageTargetModel.hpp`, `Libs/QtBridge/Source/StorageTargetModel.cpp`
- Modify: `Libs/QtBridge/Source/AdminBoxModel.cpp:20`, `Libs/QtBridge/Source/AdminViewModel.cpp:111-112,149,155,509`

**Interfaces:**
- Produces, in namespace `Pbox`:

```cpp
class DeviceStatusBoard
{
  public:
    DeviceStatusBoard();                                         // Seeds the camera row.
    std::vector<DeviceStatus> rows() const;                      // Was BoxController::status().
    void resend(std::string target_id);                          // Was BoxController::resend().
    void setObserver(std::move_only_function<void()> changed);   // Was setStatusObserver().
    void setCameraHealth(DeviceHealth health);                   // Notifies only on a change.
    void follow(BuiltDevices &devices, const BoxSettings &box);  // Was followStatusOf().
    void forget();                                               // Was forgetDeviceRows().
};
```

- Produces on `BoxController`: `DeviceStatusBoard &deviceStatus();`, valid as long as the controller.
- Produces on `StorageTargetModel`: `explicit StorageTargetModel(DeviceStatusBoard &status, QObject *parent = nullptr);`

- [ ] **Step 1: Write the failing tests in `DeviceStatusBoard.test.cpp` and list the file under `BoxTests` in `Libs/Box/CMakeLists.txt`**

Build `BuiltDevices` by hand from `TestPrinter`, `TestBuzzer` and `TestShare`, which need no shutdown when dropped here. The tests need a storage with a backlog that is safe across threads, so define a local `CountingStorage final : PhotoStorage`. It delegates `keep` and `shutdown` to an inner `TestStorage`, counts `resend` in a `std::atomic_int`, and returns a fixed map from `backlog()`.

```cpp
TEST_CASE("the camera row is there from the start", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    const auto rows = board.rows();
    REQUIRE(rows.size() == 1);
    REQUIRE(rows.front().kind == Pbox::DeviceKind::Camera);
    REQUIRE(rows.front().health == Pbox::DeviceHealth::Connecting);
}

TEST_CASE("a report from an old set of devices is dropped", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    Pbox::BoxSettings box;
    auto first = withPrinter();
    auto *old_printer = printerOf(first);
    board.follow(first, box);
    auto second = withPrinter();
    board.follow(second, box);
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    old_printer->setHealth(Pbox::DeviceHealth::Error);
    REQUIRE(changes == 0);
    REQUIRE(board.rows()[1].health == Pbox::DeviceHealth::Ok);
}

TEST_CASE("a report after forget is dropped and only the camera row stays", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    Pbox::BoxSettings box;
    auto devices = withPrinter();
    auto *printer = printerOf(devices);
    board.follow(devices, box);
    board.forget();
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    printer->setHealth(Pbox::DeviceHealth::Error);
    REQUIRE(changes == 0);
    REQUIRE(board.rows().size() == 1);
}

TEST_CASE("resend reaches the storage only while it is followed", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    Pbox::BoxSettings box;
    auto devices = withStorage();
    auto &storage = storageOf(devices);
    board.follow(devices, box);
    board.resend("nas");
    REQUIRE(storage.resent == 1);
    board.forget();
    board.resend("nas");
    REQUIRE(storage.resent == 1);
}

TEST_CASE("the camera row stays through a rebuild", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    Pbox::BoxSettings box;
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    board.setCameraHealth(Pbox::DeviceHealth::Error);
    board.setCameraHealth(Pbox::DeviceHealth::Error);
    REQUIRE(changes == 1);
    auto devices = withPrinter();
    board.follow(devices, box);
    REQUIRE(board.rows().front().health == Pbox::DeviceHealth::Error);
    board.forget();
    REQUIRE(board.rows().front().health == Pbox::DeviceHealth::Error);
}

// With the rows' lock held around the observer, this test would hang.
TEST_CASE("the observer may read the rows", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    Pbox::BoxSettings box;
    auto devices = withPrinter();
    auto *printer = printerOf(devices);
    board.follow(devices, box);
    std::vector<Pbox::DeviceStatus> seen;
    board.setObserver([&] { seen = board.rows(); });
    printer->setHealth(Pbox::DeviceHealth::Error);
    REQUIRE(seen.at(1).health == Pbox::DeviceHealth::Error);
}

TEST_CASE("a cleared observer hears nothing", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    board.setObserver({});
    board.setCameraHealth(Pbox::DeviceHealth::Error);
    REQUIRE(changes == 0);
}

// ASan and TSan do the checking here. The lock also guards the storage's lifetime.
TEST_CASE("the rows can be read while the devices change", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    Pbox::BoxSettings box;
    box.storage.push_back({.id = "nas"});
    std::atomic_bool done{false};
    std::atomic_int reads{0};
    std::jthread reader{[&] {
        while (not done)
        {
            const auto rows = board.rows();
            board.resend("nas");
            ++reads;
        }
    }};
    for (int round = 0; round < 200; ++round)
    {
        auto devices = withStorage();
        board.follow(devices, box);
        board.forget();
    }
    done = true;
    reader.join();
    REQUIRE(reads > 0);
}
```

`withPrinter()`, `printerOf()`, `withStorage()` and `storageOf()` are small local helpers. Also test that `follow()` lists rows in today's order: camera, printer, storage targets, phone download, buzzers, camera light, then `left_out`. Build the `BoxSettings` for that test so each row appears.

- [ ] **Step 2: Run the build and confirm it fails**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2 --target BoxTests)`
Expected: a compile error, because `Pbox/Box/DeviceStatusBoard.hpp` does not exist.

- [ ] **Step 3: Implement `DeviceStatusBoard` by moving the code from `BoxController`**

Move `status()`, `resend()`, `setStatusObserver()`, `followStatusOf()`, `forgetDeviceRows()`, `setHealth()`, `statusChanged()` and their members. Add the file to `Libs/Box/CMakeLists.txt`. The header forward-declares `BuiltDevices`, `BoxSettings` and `PhotoStorage`, so `StorageTargetModel` does not pull in `Devices.hpp`. Keep the existing comments that explain the locks and the generation.

`setCameraHealth` compares under `status_mutex_`, and calls `statusChanged()` after releasing it when the health changed.

- [ ] **Step 4: Run the board's tests and confirm they pass**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2 --target BoxTests) && ctest --test-dir build/gate -R '^BoxTests' -j 18`
Expected: all pass, because `BoxController` is untouched so far.

- [ ] **Step 5: Move `BoxController` onto the board**

In the header, add `DeviceStatusBoard device_status_` before `devices_`, because the devices' health observers point at it. Add `deviceStatus()`. Remove the moved methods and members. In the source:
- `followStatusOf(devices_)` becomes `device_status_.follow(devices_, store_.box())`.
- `forgetDeviceRows()` becomes `device_status_.forget()`.
- The `Photobox` observer in the constructor reduces to `device_status_.setCameraHealth(state.camera_health)`.
- `rows_.push_back` for the camera goes, because the board's constructor does it.

- [ ] **Step 6: Move the callers**

- `BoxController.test.cpp`: `rig.controller.status()` becomes `rig.controller.deviceStatus().rows()`, `setStatusObserver` becomes `deviceStatus().setObserver`, and `resend` becomes `deviceStatus().resend`. Nothing else in those tests changes.
- `StorageTargetModel`: takes `DeviceStatusBoard &` and includes `<Pbox/Box/DeviceStatusBoard.hpp>` in place of `BoxController.hpp`.
- `AdminBoxModel.cpp:20`: `storage_{controller.deviceStatus(), this}`. Its own constructor changes in Task 3.
- `AdminViewModel.cpp`: use `controller_.deviceStatus().rows()` and `.setObserver(...)`. It keeps its `BoxController &`.

- [ ] **Step 7: Run the whole developer gate**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2) && ctest --test-dir build/gate -j 18`
Expected: all tests pass, with the assertions in `BoxController.test.cpp` unchanged.

- [ ] **Step 8: Run the threaded test under the sanitizers**

Run: `cmake --preset tsan && (ulimit -v 7000000; cmake --build --preset tsan -j 2 --target BoxTests) && ctest --preset tsan -R '^BoxTests' -j 18`
Then the same with the `asan` preset.
Expected: all pass, with no reports.

- [ ] **Step 9: Commit**

```bash
git add Libs/Box Libs/QtBridge
git commit -m "refactor(box): move the device status rows out of the controller"
```

---

### Task 2: EventFonts

**Files:**
- Create: `Libs/Box/Include/Pbox/Box/EventFonts.hpp`, `Libs/Box/Source/EventFonts.cpp`
- Test: `Libs/Box/Tests/EventFonts.test.cpp`
- Modify: `Libs/Box/CMakeLists.txt`, `Libs/Box/Include/Pbox/Box/BoxController.hpp`, `Libs/Box/Source/BoxController.cpp:498-526,434-446`

**Interfaces:**
- Produces, in namespace `Pbox`:

```cpp
class EventFonts
{
  public:
    /// Gives the family name, or why the file was refused.
    using Register = std::function<std::expected<std::string, std::string>(const std::filesystem::path &)>;

    EventFonts();                                 // Uses registerCollageFont.
    explicit EventFonts(Register register_font);  // Tests count the calls.

    void load(const std::filesystem::path &event_folder);  // Was loadEventFonts().
    std::expected<std::string, std::string> add(const std::filesystem::path &file);
};
```

Only used on the settings thread, so it has no lock. The doc comment says so.

- [ ] **Step 1: Write the failing tests in `EventFonts.test.cpp` and list the file under `BoxTests`**

The fake registrar records each path, and refuses any file named `broken.ttf`. Each test writes empty files into `<temp>/fonts` with `TempDir`.

```cpp
TEST_CASE("load registers each file once, in sorted order", "[box][fonts]")
{
    // Files "b.ttf" and "a.ttf" in <folder>/fonts.
    fonts.load(folder);
    fonts.load(folder);
    REQUIRE(registered == std::vector<fs::path>{folder / "fonts" / "a.ttf", folder / "fonts" / "b.ttf"});
}

TEST_CASE("a file load refused is not tried again", "[box][fonts]")
{
    // File "broken.ttf" in <folder>/fonts.
    fonts.load(folder);
    fonts.load(folder);
    REQUIRE(registered.size() == 1);
}

TEST_CASE("a font added is not registered again by load", "[box][fonts]")
{
    const auto file = folder / "fonts" / "a.ttf";
    REQUIRE(fonts.add(file).has_value());
    fonts.load(folder);
    REQUIRE(registered == std::vector<fs::path>{file});
}

TEST_CASE("add reports a refusal and may try the same file again", "[box][fonts]")
{
    const auto file = folder / "fonts" / "broken.ttf";
    REQUIRE_FALSE(fonts.add(file).has_value());
    REQUIRE_FALSE(fonts.add(file).has_value());
    REQUIRE(registered.size() == 2);
}

TEST_CASE("a folder without fonts is the same as an empty one", "[box][fonts]")
{
    fonts.load(temp.path() / "nothing-here");
    REQUIRE(registered.empty());
}
```

- [ ] **Step 2: Run the build and confirm it fails**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2 --target BoxTests)`
Expected: a compile error, because `Pbox/Box/EventFonts.hpp` does not exist.

- [ ] **Step 3: Implement `EventFonts`**

Move the body of `loadEventFonts()` into `load()`, with `event_folder / "fonts"` in place of `store_.eventFolder() / "fonts"`. `add()` calls the registrar and remembers the path only on success. A failed `load()` remembers the path, as today, so a broken font is logged once. Use `DEFINE_LOGGER(box)`, so the log lines keep their category.

- [ ] **Step 4: Run the tests and confirm they pass**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2 --target BoxTests) && ctest --test-dir build/gate -R '^BoxTests' -j 18`
Expected: all pass.

- [ ] **Step 5: Move `BoxController` onto it**

Add `EventFonts fonts_` to the controller, replacing `known_fonts_`. Remove `loadEventFonts()`. Both of its call sites become `fonts_.load(store_.eventFolder())`. In `importFile()`, replace `registerCollageFont(copy)` and `known_fonts_.insert(copy)` with `fonts_.add(copy)`. The refusal logging and the file removal stay in `importFile()`.

- [ ] **Step 6: Run the developer gate**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2) && ctest --test-dir build/gate -j 18`
Expected: all pass, including the `[box][fonts]` cases in `BoxController.test.cpp`.

- [ ] **Step 7: Commit**

```bash
git add Libs/Box
git commit -m "refactor(box): give the record of known fonts a class of its own"
```

---

### Task 3: AdminRequests

**Files:**
- Create: `Libs/Box/Include/Pbox/Box/AdminRequests.hpp`, `Libs/Box/Source/AdminRequests.cpp`
- Test: `Libs/Box/Tests/AdminRequests.test.cpp`
- Modify: `Libs/Box/CMakeLists.txt`, `Libs/Box/Include/Pbox/Box/BoxController.hpp`, `Libs/Box/Source/BoxController.cpp`
- Modify: `Libs/Box/Tests/BoxController.test.cpp`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/AdminBoxModel.hpp`, `Libs/QtBridge/Source/AdminBoxModel.cpp`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/CollageEditorModel.hpp`, `Libs/QtBridge/Source/CollageEditorModel.cpp`
- Modify: `Libs/QtBridge/Source/AdminViewModel.cpp:80,82,457`
- Test: `Libs/QtBridge/Tests/AdminBoxModel.test.cpp`

**Interfaces:**
- Consumes: `EventFonts::add` from Task 2. `DeviceStatusBoard` from Task 1.
- Produces, in namespace `Pbox`:

```cpp
/// Any sender a request returns. It completes stopped when the box shuts down first.
template <class Value>
using RequestSender = exec::any_sender<
    exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(Value),
                                                      stdexec::set_error_t(std::exception_ptr),
                                                      stdexec::set_stopped_t()>,
                       StopQuery>>;
using QueuesSender = RequestSender<std::vector<PrinterQueue>>;
using PaperSender = RequestSender<std::expected<std::vector<PaperSize>, std::string>>;
using ImportSender = RequestSender<std::expected<std::filesystem::path, std::string>>;
using SlotsSender = RequestSender<std::expected<std::vector<std::string>, std::string>>;
using PreviewSender = RequestSender<std::expected<EncodedImage, std::string>>;

enum class ImportPlace : std::uint8_t { Templates, Certificates, Fonts };  // Moved with its comments.

struct AdminRequestsOptions
{
    ExecutorScheduler settings_thread;
    std::filesystem::path data_folder;
    /// Called on the settings thread each time, because the event may change.
    std::function<std::filesystem::path()> event_folder;
    std::function<std::vector<PrinterQueue>(std::stop_token)> list_printers;
    std::function<std::expected<std::vector<PaperSize>, std::string>(const std::string &, std::stop_token)> list_paper;
};

class AdminRequests
{
  public:
    AdminRequests(AdminRequestsOptions options, EventFonts &fonts);
    QueuesSender printerQueues();
    PaperSender paperSizes(std::string destination);
    ImportSender importFile(std::filesystem::path source, ImportPlace place);
    SlotsSender templateSlots(std::filesystem::path relative);
    PreviewSender previewCollage(CollageSettings collage);
    /// Stops at the call, from any thread. May be called twice. Unused, it needs no call at all.
    ShutdownSender shutdown();
};
```

- Produces on `BoxController`: `AdminRequests &adminRequests();`, valid as long as the controller.
- Produces on the models: `AdminBoxModel(AdminRequests &requests, DeviceStatusBoard &status, QObject *parent = nullptr)` and `CollageEditorModel(AdminRequests &requests, AdminSessionModel &sessions, QObject *parent = nullptr)`.

- [ ] **Step 1: Write the failing tests in `AdminRequests.test.cpp` and list the file under `BoxTests`**

Use a local `RequestsRig` with a `TempDir`, a `ManualExecutor settings`, a mutable `fs::path event_folder`, recording listing functions, an `EventFonts` with a fake registrar, and the `AdminRequests`. Its destructor calls `shutdown()`, runs `settings` and `sync_wait`s the result, so a failing check never leaves work behind. Local helpers spawn a sender into an `exec::async_scope` and record its value or its stop.

```cpp
TEST_CASE("a listing runs on the settings thread", "[box][requests]")
{
    RequestsRig rig;
    auto answer = rig.spawn(rig.requests.printerQueues());
    REQUIRE_FALSE(rig.listed);
    rig.settings.runReady();
    REQUIRE(rig.listed);
    REQUIRE(answer.value.has_value());
}

TEST_CASE("a request after shutdown completes stopped and runs nothing", "[box][requests]")
{
    RequestsRig rig;
    stdexec::sync_wait(rig.requests.shutdown());
    auto answer = rig.spawn(rig.requests.printerQueues());
    rig.settings.runReady();
    REQUIRE(answer.stopped);
    REQUIRE_FALSE(rig.listed);
}

TEST_CASE("an unused instance can go without a shutdown", "[box][requests]")
{
    // Constructed directly, not through the rig. Passing means the destructor does not terminate.
    Pbox::Testing::ManualExecutor settings;
    Pbox::EventFonts fonts{[](const fs::path &) { return std::expected<std::string, std::string>{"family"}; }};
    Pbox::AdminRequests requests{optionsOn(settings), fonts};
}

TEST_CASE("a second shutdown is harmless", "[box][requests]")
{
    RequestsRig rig;
    stdexec::sync_wait(rig.requests.shutdown());
    stdexec::sync_wait(rig.requests.shutdown());
}

// A real thread, because the listing has to be inside its function when the stop comes.
TEST_CASE("a shutdown ends a listing that waits", "[box][requests]")
{
    Pbox::AsioExecutor thread{"test-settings"};
    std::binary_semaphore started{0};
    std::atomic_bool saw_stop{false};
    auto options = optionsOn(thread);
    options.list_printers = [&](std::stop_token stop) {
        started.release();
        // Bounded, so a missing stop fails the check instead of hanging the run.
        for (int turn = 0; turn < 10'000 and not stop.stop_requested(); ++turn)
        {
            std::this_thread::sleep_for(1ms);
        }
        saw_stop = stop.stop_requested();
        return std::vector<Pbox::PrinterQueue>{};
    };
    Pbox::EventFonts fonts;
    Pbox::AdminRequests requests{std::move(options), fonts};
    exec::async_scope scope;
    scope.spawn(requests.printerQueues() | stdexec::then([](auto) noexcept {}) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    started.acquire();
    stdexec::sync_wait(requests.shutdown());
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(saw_stop);
    thread.stop();
}

TEST_CASE("a copy goes to the event that is current when it runs", "[box][requests]")
{
    RequestsRig rig;
    writeText(rig.dir.path() / "stick" / "a.svg", "x");
    auto answer = rig.spawn(rig.requests.importFile(rig.dir.path() / "stick" / "a.svg", Pbox::ImportPlace::Templates));
    rig.event_folder = rig.dir.path() / "events" / "other";
    rig.settings.runReady();
    REQUIRE(answer.value->has_value());
    REQUIRE(**answer.value == fs::path{"templates/a.svg"});
    REQUIRE(fs::exists(rig.event_folder / "templates" / "a.svg"));
}

TEST_CASE("a certificate goes to the data folder", "[box][requests]")
{
    RequestsRig rig;
    writeText(rig.dir.path() / "stick" / "ca.pem", "x");
    auto answer = rig.spawn(rig.requests.importFile(rig.dir.path() / "stick" / "ca.pem", Pbox::ImportPlace::Certificates));
    rig.settings.runReady();
    REQUIRE(**answer.value == fs::path{"certificates/ca.pem"});
    REQUIRE(fs::exists(rig.data_folder / "certificates" / "ca.pem"));
}

TEST_CASE("a refused font leaves no file behind", "[box][requests]")
{
    RequestsRig rig;  // The fake registrar refuses "broken.ttf".
    writeText(rig.dir.path() / "stick" / "broken.ttf", "x");
    auto answer = rig.spawn(rig.requests.importFile(rig.dir.path() / "stick" / "broken.ttf", Pbox::ImportPlace::Fonts));
    rig.settings.runReady();
    REQUIRE_FALSE(answer.value->has_value());
    REQUIRE_FALSE(fs::exists(rig.event_folder / "fonts" / "broken.ttf"));
}
```

- [ ] **Step 2: Add the regression tests for Review Focus 1 and 3**

In `AdminBoxModel.test.cpp`:

```cpp
TEST_CASE("a printer list still queued at shutdown lets the model go", "[admin][box][printer]")
{
    AdminRig f;
    f.admin.box()->refreshPrinters();
    // Not settled, so the listing is still queued when the box shuts down.
    f.rig.shutDown();
    QCoreApplication::processEvents();
    REQUIRE(f.admin.box()->printerProblem().isEmpty());
    // The real check is the rig's destructor: the model's sync_wait must not hang.
}
```

In `BoxController.test.cpp`:

```cpp
TEST_CASE("devices that cannot be built at the start end in an exception", "[box]")
{
    Pbox::Testing::TempDir dir;
    Pbox::Testing::ManualRuntime manual;
    Pbox::Testing::ManualExecutor settings;
    Pbox::Testing::ManualExecutor devices;
    Pbox::Testing::TestCamera camera;
    REQUIRE_THROWS_AS(
        Pbox::BoxController(Pbox::BoxControllerOptions{
            .data_folder = dir.path(),
            .runtime = manual.runtime(),
            .settings_thread = Pbox::ExecutorScheduler{settings},
            .printer_thread = Pbox::ExecutorScheduler{devices},
            .storage_thread = Pbox::ExecutorScheduler{devices},
            .camera = camera,
            .build_devices = [](const Pbox::DeviceContext &) -> Pbox::BuiltDevices {
                throw std::runtime_error{"no devices"};
            }}),
        std::runtime_error);
}
```

The second test should pass already, and it guards the move.

- [ ] **Step 3: Run the build and confirm it fails**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2 --target BoxTests)`
Expected: a compile error, because `Pbox/Box/AdminRequests.hpp` does not exist.

- [ ] **Step 4: Implement `AdminRequests` by moving the code from `BoxController`**

Move `printerQueues()`, `paperSizes()`, `importFile()`, `templateSlots()`, `previewCollage()`, `importTarget()`, `previewOf()`, `kPreviewLongestSide`, `ImportPlace` and the five aliases, now built on `RequestSender`. Each request stays `scope_.nest(stdexec::schedule(settings_thread) | stdexec::then(...))`. Read `options_.event_folder()` inside the `then`, never at the call.

`shutdown()` requests `listing_stop_` and `scope_` at the call, and returns `scope_.on_empty()` as a `ShutdownSender`. Use `DEFINE_LOGGER(box)`, so the log lines keep their category. Keep the existing comments. `AdminRequests.cpp` must not include `Pbox/Devices/Cups/Queues.hpp`.

- [ ] **Step 5: Run the new tests and confirm they pass**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2 --target BoxTests) && ctest --test-dir build/gate -R '^BoxTests' -j 18`
Expected: all pass.

- [ ] **Step 6: Move `BoxController` onto it**

Declare `AdminRequests requests_` after `store_` and `fonts_`. A private `AdminRequestsOptions requestOptions()`, used in the initializer list, builds:
- `event_folder` as `[this] { return store_.eventFolder(); }`.
- `list_printers`: when `options_.list_printers` is set, a wrapper that ignores the token. Otherwise it calls `listCupsQueues(kPrinterAnswer, std::move(stop))`.
- `list_paper`: the same, with `options_.list_paper` and `listPaperSizes(destination, kPrinterAnswer, std::move(stop))`.

`kPrinterAnswer` stays in `BoxController.cpp`.

`BoxController::shutdown()` calls `requests_.shutdown()` where it called `listing_stop_.request_stop()`, and passes the sender on: `exec::task<void> shutDownAll(ShutdownSender requests_done)`. Await it right after `co_await scope_.on_empty()`, so the devices still stop last.

Add `adminRequests()`, and remove the moved methods, aliases and `listing_stop_`.

- [ ] **Step 7: Move the callers**

- `BoxController.test.cpp`: `rig.controller.templateSlots`, `previewCollage` and `importFile` become `rig.controller.adminRequests().…`.
- `AdminBoxModel`: takes `AdminRequests &requests, DeviceStatusBoard &status`, keeps `requests_`, builds `storage_{status, this}`, and includes `<Pbox/Box/AdminRequests.hpp>` in place of `BoxController.hpp`.
- `CollageEditorModel`: takes `AdminRequests &`, and includes the same header in place of `BoxController.hpp`.
- `AdminViewModel.cpp`: `box_{controller.adminRequests(), controller.deviceStatus(), this}`, `collage_{controller.adminRequests(), sessions_, this}`, and `controller_.adminRequests().importFile(...)`.

- [ ] **Step 8: Run the whole developer gate**

Run: `(ulimit -v 7000000; cmake --build build/gate -j 2) && ctest --test-dir build/gate -j 18`
Expected: all pass, including the QML suites, with the existing assertions unchanged.

- [ ] **Step 9: Run the sanitizers**

Run: `(ulimit -v 7000000; cmake --build --preset tsan -j 2 --target BoxTests QtBridgeTests) && ctest --preset tsan -R '^(BoxTests|QtBridgeTests)' -j 18`
Then `(ulimit -v 7000000; cmake --build --preset asan -j 2) && ctest --preset asan -j 18`
Expected: all pass, with no reports.

- [ ] **Step 10: Commit**

```bash
git add Libs/Box Libs/QtBridge
git commit -m "refactor(box): move the admin's requests out of the controller"
```

---

### Task 4: Tidy BoxController and run the closing gates

**Files:**
- Modify: `Libs/Box/Include/Pbox/Box/BoxController.hpp`, `Libs/Box/Source/BoxController.cpp`

**Interfaces:**
- Consumes: all of Tasks 1 to 3. No public API changes here.

- [ ] **Step 1: Remove what the controller no longer needs**

From the header and source, remove includes that nothing uses any more, such as `<set>`, `<stop_token>`, `FileImport.hpp`, `CollageFonts.hpp`, `CollageTemplate.hpp`, `Render.hpp`, `Jpeg.hpp`, `TestPattern.hpp` and `<format>`. Keep `Queues.hpp`, for the listing wrappers. Add any direct include that a bridge source relied on getting through `BoxController.hpp`.

- [ ] **Step 2: Update the class comment**

Say what the class still does: it owns the settings store, the devices and the `Photobox`, it runs one settings change at a time, and it rebuilds the devices. Name `deviceStatus()` and `adminRequests()` as the way to the rest. Keep the existing explanation of how a change waits for a quiet box.

- [ ] **Step 3: Check that the old surface is gone**

Run: `grep -nE '\b(printerQueues|paperSizes|importFile|templateSlots|previewCollage|setStatusObserver|followStatusOf|forgetDeviceRows|loadEventFonts|known_fonts_|listing_stop_|rows_)\b' Libs/Box/Include/Pbox/Box/BoxController.hpp Libs/Box/Source/BoxController.cpp`
Expected: no output.

- [ ] **Step 4: Run all gates**

Run, one after the other:

```bash
(ulimit -v 7000000; cmake --build build/gate -j 2) && ctest --test-dir build/gate -j 18
(ulimit -v 7000000; cmake --build --preset asan -j 2) && ctest --preset asan -j 18
(ulimit -v 7000000; cmake --build --preset tsan -j 2 --target BoxTests QtBridgeTests) && ctest --preset tsan -R '^(BoxTests|QtBridgeTests)' -j 18
nix flake check --option cores 6 --max-jobs 1 -L
```

Expected: all pass. The flake check also builds `apiDocs`, where Doxygen fails on a warning in the new headers.

- [ ] **Step 5: Commit**

```bash
git add Libs/Box
git commit -m "refactor(box): leave the controller with settings changes and device rebuilds"
```
