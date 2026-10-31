# Presentation and Printing Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A finished photo or collage stays on a presentation screen with a print offer. Guests add copies by tapping, the box prints them through CUPS in the background, and a press of another session's buzzer ends the presentation and starts that session.

**Architecture:**
- **The core** gets a `Printer` interface. The box owns every print job, so a job outlives the session that ordered it. `Photobox::trigger(session_id)` applies the buzzer rules from the spec. It only asks the running session whether a press means something and whether it can make way, so the box still does not know what a session is.
- **`Libs/Sessions`** gets a `Presenter` that both session kinds share, like `ShotRunner`. It shows the result, counts copies, confirms them after a short idle time and ends the session.
- **`Libs/Devices/Cups`** is a new Qt-free library that prints through libcups 2.4 on its own thread and polls the printer's state. Its tests print to `ippeveprinter`, CUPS's own IPP printer simulator, so real libcups runs in CI without a CUPS daemon.
- **The settings** gain print modes, copy limits and the box's printer. **The Qt layer** gets a plain presentation screen with a print block. The storyboard look and the QR codes come in plans 8 and 9.

**Tech Stack:** C++26 (GCC 16), libcups 2.4.19 (nixpkgs `cups`), stdexec, Catch2 3, Qt 6.12 Quick for the bridge and the guest UI.

**Spec:** `docs/superpowers/specs/2026-10-31-core-rewrite-design.md`. The relevant sections are "Printing", "Input on the presentation screen", "Sessions" (completion), "Concurrency model", "Testing" (printer fakes, printer out of paper) and "Guest UI" step 5.

## Plan series

This is plan 5 of 10. Plans 1–4 are done.
- **Plan 6 (storage):** it takes the camera original and the rendered collage. This plan moves them into the print job, so plan 6 must store each one before it reaches `Presenter::show()`.
- **Plan 7 (buzzers):** it calls `Photobox::trigger()` and adds the print-window LED effect.
- **Plan 8 (phone download):** it adds the QR block to the presentation screen.
- **Plan 9 (admin):** it lists CUPS destinations and their options, shows printer health on the status page and swaps the printer live. The storyboard adds the note that says when the next round starts.

## Global Constraints

- No Qt headers, types or link dependency in any library under `Libs/` except `Libs/QtBridge` and `Libs/GuestUi`. `Libs/Devices/Cups` is Qt-free.
- C++26 with GCC 16. No C++26 contracts. Reflection stays confined to `Libs/Settings/Source/Json.cpp`.
- One thread owns core state. Core code never locks. CUPS calls block, so they run on the printer's own thread, never on the core.
- All async work is owned by an async scope and is stopped and drained on shutdown.
- Guests are never blocked by a slow or broken printer, and never see a technical error. Printer problems go to the log, and to the admin status page in plan 9.
- Every piece of data has one owner. Image data is move-only. No `std::shared_ptr` for data ownership in public interfaces.
- Session setting changes never affect a session in progress.
- Printing uses libcups directly, wrapped in small RAII types. Printers are set up beforehand with CUPS's own tools.
- Comments explain intent, are real and easy sentences, are short, and never join sentences with `;`. Doc comments use Doxygen syntax.
- Commit messages follow Conventional Commits and carry no Claude co-author or attribution line.
- Every new library has its tests in `Tests/` next to it, named `<Name>.test.cpp`, run through CTest and `nix flake check`. No test depends on a path that exists only on one machine.
- Builds on this machine run with at most 6 parallel jobs (`-j 6`, `--option cores 6`).

### Rules decided for this plan

- **Print modes** are set per session: `off`, `on_request` (the default) and `always`. Without a printer in box.json, nothing is offered in any mode.
- **One print job per session:**
  - Guests count copies, and then the copies print as one job. After that the offer is over, and the guest sees "printing".
  - The image moves into the job, so the photo is never copied in memory.
  - **On request:** the offer starts at 0 copies. Each press adds one, up to the session's `max_copies` (default 3, allowed 1–10).
  - **Always:** the offer starts at 1 copy with the confirm timer already running. Further presses add copies the same way.
  - **Confirming:** the copies print once nobody adds another for the event's `print_confirm_delay` (default 4 s, allowed 1–60 s). Reaching `max_copies` prints at once.
- **What prints:** a single session prints the camera original. A collage prints the rendered collage at 300 dpi, as in plan 4.
- **The presentation** ends `preview_duration` after it starts. Each counted copy restarts that time.
- **Counted copies always print.** When the presentation times out or makes way for another session, copies that are counted but not confirmed are sent at once. At shutdown they are dropped, and that is logged.
- **Input rules (the box):**
  - `startSession(id)`, from a session button: while idle it starts the session. Otherwise it asks the running session to make way and then starts `id`.
  - `trigger(id)`, a session's buzzer:
    - While idle, it starts `id`.
    - For the running session's own buzzer, the box first passes the press on. If the press means nothing to the session, the box asks it to make way and then starts `id` anew.
    - Another session's buzzer asks the running session to make way and then starts `id`.
  - `press()`, a tap on the screen, only goes to the running session.
  - **Making way:** a session makes way only while it presents its result. During a countdown, a capture or a collage it refuses, and the start is ignored.
  - **No Idle between sessions:** when one session makes way for another, no Idle state is published in between.
  - **Camera not ready:** starts are ignored as before, and a presenting session is not asked to make way.
- **Print jobs:**
  - **Ownership:** the box spawns each job into its own scope, not into the session's host. Ending a session therefore never stops a job. Shutting the box down stops jobs that are still being sent.
  - **Order:** the printer runs one job at a time.
  - **Failures:** a failed job is logged with the printer's reason and is not retried. CUPS itself holds jobs for a printer that is offline or out of paper. Only a missing destination loses a job.
- **The printer's health** is polled every 10 s on the printer thread with an IPP Get-Printer-Attributes request:
  - **Error:** an unreachable printer, the `stopped` state, or any `printer-state-reasons` keyword other than `none`. Keywords ending in `-report` or `-warning` are left out.
  - **Ok:** everything else.
  - **The core** does not observe printer health yet, and the CUPS library logs each change itself. Plan 9 shows the health on the status page.
- **Destinations:** box.json names either a CUPS queue or an IPP address (anything containing `://`).
  - A queue is looked up with `cupsGetNamedDest(CUPS_HTTP_DEFAULT, name, nullptr)` and connected with `CUPS_DEST_FLAGS_NONE`.
  - An address uses `cupsGetDestWithURI` and `CUPS_DEST_FLAGS_DEVICE`. That was verified against `ippeveprinter -r off`.
  - The options in box.json, such as `"media": "4x6.Borderless"`, are sent with every job, along with `copies`. The job title is `"Photobox"` and its format is `image/jpeg`.
- **JSON:** plain `int` fields are new. They are written as JSON integers, and a value that does not fit an `int` gives `"must be a whole number"`.

## Review Focus

1. **A guest hammering the print button or buzzer.** Expected: exactly `max_copies` copies in one job, printed the moment the maximum is reached, and nothing after that. Test in Task 3.
2. **The next guest pressing another session's buzzer while copies are still being counted.** Expected: the counted copies print at once, the new session's countdown starts, and no Idle screen flashes in between. Tests in Tasks 2 and 3.
3. **A printer that is unplugged, unreachable or not set up in CUPS**, at start or mid-event. Expected: the box starts and keeps running, guests can still tap "print", and the failure only reaches the log. Tests in Tasks 2, 4 and 6.
4. **Switching the box off while a job is being sent to a slow printer.** Expected: shutdown completes promptly and nothing crashes. A CUPS call that is already running finishes on the printer thread. Tests in Tasks 2 and 4.
5. **Buzzers pressed during a countdown or a capture**, by the same session or another one. Expected: the running session keeps going and no second session starts. Test in Task 2.

---

### Task 1: Print settings

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/PrintMode.hpp` (listed in Core's header set)
- Modify: `Libs/Settings/Include/Pbox/Settings/Settings.hpp`, `Libs/Settings/Source/Json.cpp`, `Libs/Settings/Source/Validation.cpp`, `Documentation/settings.md`
- Test: `Libs/Settings/Tests/Json.test.cpp`, `Libs/Settings/Tests/Validation.test.cpp`

**Interfaces:**
- Consumes: the plan 3 and 4 settings structs, the JSON layer and `validate`.
- Produces (namespace `Pbox`):
  - `enum class PrintMode : std::uint8_t { Off, OnRequest, Always };` in `Pbox/Core/PrintMode.hpp`.
  - `SessionSettings` gains `PrintMode print{PrintMode::OnRequest};` and `int max_copies{3};`, both after `color` and before `collage`.
  - `EventSettings` gains `std::chrono::seconds print_confirm_delay{4};` after `next_shot_timeout`.
  - `struct PrinterSettings { std::string destination; std::map<std::string, std::string> options; bool operator==(const PrinterSettings &) const = default; };`
  - `BoxSettings` gains `std::optional<PrinterSettings> printer{};` as its last member.

- [ ] **Step 1: Write the failing tests**
  - `Json.test.cpp`:
    - `"print settings round-trip"`:
      - a session with `print = PrintMode::Always`, `max_copies = 5` writes `"print": "always"` and `"max_copies": 5`;
      - a box with `printer = {"Canon_SELPHY", {{"media", "4x6.Borderless"}}}` writes that printer;
      - both read back equal.
    - `"whole numbers are checked"`: `"max_copies": 2.5` and `"max_copies": 99999999999` both fail with field `"sessions[0].max_copies"` and `"must be a whole number"`.
    - `"old files without print fields still load"`: plan 4 JSON gives `print == PrintMode::OnRequest`, `max_copies == 3`, `print_confirm_delay == 4s` and `printer == std::nullopt`.
  - `Validation.test.cpp`:
    - `"copies are limited"`: `max_copies` 0 and 11 give `"sessions[0].max_copies"` with `"must be between 1 and 10"`.
    - `"the print confirm delay is checked"`: 0 s gives `"must be at least 1 second"` and 61 s gives `"must be at most 60 seconds"`, both on `"print_confirm_delay"`.
    - `"a printer needs a destination"`: an empty `destination` gives `"printer.destination"` with `"must not be empty"`. An empty option key gives `"printer.options"` with `"option names must not be empty"`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target Settings2Tests -j 6`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - **Reading:** read `int` as `int64_t` and range-check it. A double or a value out of range gives `"must be a whole number"`.
  - **Writing:** write `int` as an integer.
  - **Validation:** add the rules in struct order. Box rules go into the box validation.
  - **Docs:** `Documentation/settings.md` gets the three session and event fields in the event.json table. A new section "Printer", after the box.json section, gives an example of each destination form and points to `lpstat -e` and `lpoptions -p <name> -l` for the names.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R Settings2Tests`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(settings): describe print modes and the printer`.

---

### Task 2: Print jobs and the input rules in the core

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/Printer.hpp`, `Libs/Core/Include/Pbox/Core/ShutdownSender.hpp`
- Create: `Libs/TestSupport/Include/Pbox/Testing/TestPrinter.hpp`, `Libs/TestSupport/Source/TestPrinter.cpp`
- Modify: `Libs/Core/Include/Pbox/Core/Camera.hpp` (moves `ShutdownSender` out), `Session.hpp`, `GuestState.hpp`, `Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`, `Libs/Sessions/Source/SingleSession.cpp`, `Libs/Sessions/Source/CollageSession.cpp`, every `Photobox` construction in tests and `Apps/Photobox/main.cpp` (passes `nullptr` for now)
- Test: `Libs/Core/Tests/Photobox.test.cpp`

**Interfaces:**
- Consumes: `PrintMode` from Task 1 (only through `PrintOffer`'s users in Task 3).
- Produces (namespace `Pbox`):
  - `Pbox/Core/ShutdownSender.hpp` holds the existing `ShutdownSender` alias. `Camera.hpp` includes it.
  - `Pbox/Core/Printer.hpp`:
    - `struct PrintJob { EncodedImage image; int copies{1}; };`
    - `using PrintCompletions = stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>;`
    - `using PrintSender = exec::any_sender<exec::any_receiver<PrintCompletions, StopQuery>>;`
    - `class Printer`, non-copyable and non-movable with a virtual destructor:
      - `virtual PrintSender print(PrintJob job) = 0;`
      - `virtual void setHealthObserver(HealthObserver observer) = 0;`
      - `virtual ShutdownSender shutdown() = 0;`
    - Its doc comment states the camera's promises: a prompt `set_stopped` on stop, `print()` may throw, and `shutdown()` must complete before destruction.
  - `GuestState.hpp`:
    - `GuestScreen::Preview` is renamed `GuestScreen::Presentation`, documented as "the finished photo or collage, with the print offer when there is one". Update every user, including `Libs/QtBridge` and the QML `Screen.Preview` references.
    - `struct PrintOffer { int copies{0}; int max_copies{1}; bool sent{false}; std::chrono::milliseconds confirm_delay{0}; };`
    - `SessionView` gains `std::optional<PrintOffer> print{};` as its last member.
  - `Session.hpp`:
    - `SessionContext` gains `virtual bool canPrint() const = 0;` (a printer is configured) and `virtual void print(PrintJob job) = 0;`. The job belongs to the box, so it still prints after the session ended. Without a printer, `print()` logs and drops the job.
    - `Session::press()` now returns `bool`: false when the press means nothing to the session right now.
    - `Session` gains `virtual bool makeWay() = 0;`. A session that only presents its result hands off what guests asked for, finishes and returns true. Otherwise it returns false and keeps running.
  - `Photobox`:
    - `Photobox(Runtime runtime, Camera &camera, Printer *printer, PhotoboxConfig config);` A null printer means none is configured. A printer outlives the box's shutdown.
    - `void trigger(std::string session_id);` stands for a press of that session's buzzer.
    - `startSession(id)` follows the input rules above.
  - `Pbox::Testing::TestPrinter final : Printer`. Like `TestCamera`, its jobs stay pending until the test acts:
    - `std::size_t pendingJobs() const;`
    - `const PrintJob &oldestJob() const;`
    - `void completeJob();`
    - `void failJob(std::exception_ptr error);`
    - It terminates if it is destroyed with a job pending.
  - `SingleSession` and `CollageSession` return `false` from `makeWay()` and from `press()` where nothing happens, until Task 3.

- [ ] **Step 1: Write the failing tests** in `Photobox.test.cpp`. Extend `ProbeSession` so a test sets what `press()` and `makeWay()` return, and so it logs `"makeWay"`.
  - `"a start makes way for a presenting session"`: probe `a` runs with `makeWay` returning true. `startSession("b")` logs `"makeWay"` for `a`, then starts `b`. The observer never sees `GuestScreen::Idle` between the two.
  - `"a busy session is not interrupted"`: `makeWay` returns false. `startSession("b")` and `trigger("b")` both leave `a` running, and `b` never starts.
  - `"the own buzzer presses first"`: `trigger("a")` while `a` runs logs `"press"`, and `a` keeps running.
  - `"the own buzzer starts again when the press means nothing"`: with `press` false and `makeWay` true, `trigger("a")` logs `"press"` and `"makeWay"`, then a second `a` starts.
  - `"a buzzer starts its session while idle"`: `trigger("a")` from idle starts `a`.
  - `"no start while the camera is away, not even through a buzzer"`: with the camera at `Error`, `trigger("b")` does not call `makeWay`.
  - `"print jobs outlive their session"`: the probe calls `context.print({EncodedImage{bytes}, 2})` and then `finish()`. The box goes idle, the printer holds one pending job with 2 copies, and `completeJob()` changes nothing visible.
  - `"a failed print job leaves the box running"`: `failJob(...)`, then a new session starts normally.
  - `"shutdown stops a job that is still being sent"`: with one pending job, `shutdown()` completes and the printer has no pending jobs left.
  - `"without a printer nothing can print"`: `context.canPrint()` is false, and `print()` does not crash.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target CoreTests -j 6`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - **Jobs** are spawned with `box_.scope_.spawn(printer->print(std::move(job)) | upon_error(log "A print job failed: …") | upon_stopped(log))`. A throwing `print()` is caught and logged.
  - **No Idle in between:** a `handing_over_` flag around `makeWay()` stops `returnToIdle()` from publishing. `handleStart` publishes next. Settings that are pending still apply in `returnToIdle()`.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R "CoreTests|SessionsTests|GPhoto2Tests"`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(core): let print jobs outlive sessions and route buzzers`.

---

### Task 3: The presentation

**Files:**
- Create: `Libs/Sessions/Include/Pbox/Sessions/Presenter.hpp`, `Libs/Sessions/Source/Presenter.cpp`
- Modify: `ShotRunner.hpp/.cpp`, `SingleSession.hpp/.cpp`, `CollageSession.hpp/.cpp` in `Libs/Sessions`, `Libs/TestSupport/Include/Pbox/Testing/Sessions.hpp`
- Test: `Libs/Sessions/Tests/Presenter.test.cpp`, `Libs/Sessions/Tests/CollageSession.test.cpp`

**Interfaces:**
- Consumes: `PrintMode` (Task 1), and `PrintJob`, `PrintOffer`, `SessionContext::canPrint/print`, `Session::press/makeWay` and `TestPrinter` (Task 2).
- Produces (namespace `Pbox`):
  - `ShotEvents::taken` becomes `std::move_only_function<void(TakenShot shot)>`, with `struct TakenShot { PixelBuffer preview; std::optional<EncodedImage> slot_photo; EncodedImage original; };`. The original is handed on, not freed.
  - `struct PrintRules { PrintMode mode{PrintMode::OnRequest}; int max_copies{3}; std::chrono::seconds confirm_delay{4}; bool operator==(const PrintRules &) const = default; };`
  - `class Presenter`, non-copyable:
    - `Presenter(SessionContext &context, SessionView &view, PrintRules rules);`
    - `void show(PixelBuffer preview, EncodedImage printable);` delivers the preview, publishes `Presentation` with the offer, and finishes the session when the presentation is over.
    - `bool press();` adds a copy. It returns false when no offer is open: there is no printer, the mode is off, the presentation has not started, or the copies were sent.
    - `bool makeWay();` sends the counted copies and finishes. It returns false before `show()`.
  - `SessionFactory singleSession(PrintRules print = {});`
  - `CollagePlan` gains `PrintRules print{};`.
  - `withSingleSessions` keeps using the default rules.

- [ ] **Step 1: Write the failing tests** in `Presenter.test.cpp`. Each runs a single session through a `Photobox` with `ManualExecutor`, `TestCamera` and `TestPrinter` up to `Presentation`. `preview_duration` is 6 s and `confirm_delay` is 4 s.
  - `"presses add copies and the idle time prints them"`:
    - Two `press()` calls give `print == PrintOffer{2, 3, false, 4000ms}`.
    - After 4 s there is one job with 2 copies, and its bytes equal the camera's photo. The offer reads `sent == true`.
  - `"copies stop at the maximum and print at once"`:
    - The 3rd press sends one job with 3 copies without waiting.
    - A 4th press changes nothing.
    - `trigger` with the same session id then starts a new countdown.
  - `"always prints one copy unless more are added"`: the offer opens at 1 copy, and after 4 s one job with 1 copy is sent.
  - `"nothing is offered when printing is off or no printer is set"`: `print == std::nullopt` in both cases. `press()` sends nothing, and the same session's `trigger` starts again.
  - `"each copy keeps the result on screen longer"`:
    - A press at 5 s keeps the screen at `Presentation` at 10 s.
    - The screen is `Idle` at 11 s.
  - `"counted copies print when the next session starts"`: after 2 presses, `trigger("other")` sends 2 copies at once, and `other` shows `Countdown`.
  - `"counted copies print when the presentation ends first"`: with `confirm_delay` 10 s, 1 press, then 6 s pass. 1 copy is sent and the box is `Idle`.
  - `"counted copies are dropped at shutdown"`: after 1 press, `shutdown()` completes and sends no job.
  - `CollageSession.test.cpp`, `"a collage prints the collage"`: after the presentation opens, 1 press and 4 s send one job. Its bytes decode, with TurboJPEG's header read, to the template's print size.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target SessionsTests -j 6`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - **ShotRunner** moves the original into `TakenShot` after decoding.
  - **SingleSession** passes the original to `Presenter::show`.
  - **CollageSession** drops the originals (plan 6 stores them). Its render returns the collage JPEG together with the preview, and both go to `Presenter::show`.
  - **press():** each session forwards to the presenter once it presents. A collage keeps its `WaitingForPress` meaning before that.
  - **Timers** use a phase counter, as in `CollageSession`, so a superseded confirm or end timer does nothing.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R "SessionsTests|CoreTests"`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(sessions): present results with a print offer`.

---

### Task 4: The CUPS printer

**Files:**
- Create: `Libs/Devices/Cups/CMakeLists.txt`
- Create: `Libs/Devices/Cups/Include/Pbox/Devices/Cups/CupsPrinter.hpp`, `Libs/Devices/Cups/Include/Pbox/Devices/Cups/PrinterState.hpp`
- Create: `Libs/Devices/Cups/Source/CupsPrinter.cpp`, `Libs/Devices/Cups/Source/PrinterState.cpp`, `Libs/Devices/Cups/Source/Handles.hpp`
- Modify: `Libs/Devices/CMakeLists.txt`, the root `CMakeLists.txt` (`pkg_check_modules(cups REQUIRED IMPORTED_TARGET cups)`), `Nix/photobox.nix` (`cups` in `buildInputs`, `cups` in `nativeCheckInputs` for `ippeveprinter`), and `Nix/devshell.nix` if the dev shell does not inherit check inputs
- Test: `Libs/Devices/Cups/Tests/PrinterState.test.cpp`, `Libs/Devices/Cups/Tests/CupsPrinter.test.cpp`, `Libs/Devices/Cups/Tests/IppEvePrinter.hpp`

**Interfaces:**
- Consumes: `Printer`, `PrintJob`, `PrintSender` and `ShutdownSender` (Task 2), `ExecutorScheduler` and `HealthObserver` (core).
- Produces (namespace `Pbox`):
  - `struct PrinterState { DeviceHealth health; std::string problem; };` and `PrinterState printerState(int ipp_state, const std::vector<std::string> &reasons);` These follow the health rules above. `problem` lists the counted reasons, comma-separated, or reads `"stopped"`.
  - `struct CupsPrinterOptions { std::string destination; std::map<std::string, std::string> options; std::chrono::milliseconds health_interval{10'000}; };`
  - `class CupsPrinter final : public Printer`:
    - `CupsPrinter(ExecutorScheduler printer_thread, CupsPrinterOptions options);`
    - Its destructor terminates unless `shutdown()` completed.
  - Library `Photobox::CupsPrinter`, linking `Photobox::Core2` PUBLIC and `PkgConfig::cups` and `Photobox::Logging2` PRIVATE.

- [ ] **Step 1: Write the failing tests.**
  - `PrinterState.test.cpp`:
    - `"a working printer is ok"`: `(3, {"none"})` and `(4, {})` give Ok.
    - `"stopped or empty printers are errors"`: `(5, {"none"})` gives Error with `"stopped"`. `(3, {"media-empty-error", "toner-low-report"})` gives Error with `"media-empty-error"`.
    - `"warnings and reports do not count"`: `(3, {"toner-low-warning", "cover-open-report"})` gives Ok.
  - `IppEvePrinter.hpp`, a test helper:
    - It starts `$IPPEVEPRINTER -r off -n localhost -p <port> -d <TempDir> -k -f image/jpeg "Photobox Test"` with `posix_spawn`. The port is free: bind port 0, read it, close it.
    - It waits up to 5 s until the port accepts, and kills the process in its destructor.
    - `uri()` returns `"ipp://localhost:<port>/ipp/print"`.
    - `documents()` lists the kept files.
    - `int copiesOf(int job_id)` reads `copies` through IPP Get-Job-Attributes.
  - `CupsPrinter.test.cpp`:
    - `"a job reaches the printer with its copies"`: printing `{bytes, 2}` with `sync_wait` leaves one document with exactly those bytes, and `copiesOf(1) == 2`.
    - `"box options travel with the job"`: with `options = {{"media", "na_index-4x6_4x6in"}}`, the job's `media-col` or `media` attribute names that size.
    - `"an unreachable printer fails the job"`: a destination on a closed port makes `sync_wait` throw, and the message contains the destination.
    - `"health follows the printer"`, with `health_interval` 100 ms: the health is Ok while the printer runs, and Error within 2 s after the helper is destroyed.
    - `"shutdown completes during a health check"`: start, then `shutdown()` at once. It completes and the destructor does not terminate.
  - In `CMakeLists.txt`: `find_program(PHOTOBOX_IPPEVEPRINTER ippeveprinter REQUIRED)` when `BUILD_TESTING`. Pass it through `ENVIRONMENT "IPPEVEPRINTER=${PHOTOBOX_IPPEVEPRINTER}"`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --preset developer && cmake --build --preset developer --target CupsTests -j 6`. Expected: compile errors.
- [ ] **Step 3: Implement.**
  - **Handles:** `Handles.hpp` holds `std::unique_ptr` aliases with deleters for `cups_dest_t` (`cupsFreeDests(1, …)`), `cups_dinfo_t`, `http_t` (`httpClose`), `ipp_t` (`ippDelete`) and a small owner for the `cups_option_t` array.
  - **Jobs:** each `print()` schedules onto the printer thread and goes through these steps:
    1. connect;
    2. `cupsCopyDestInfo`;
    3. `cupsCreateDestJob` with the box options plus `copies`;
    4. `cupsStartDestDocument(…, "image/jpeg", …, 1)`;
    5. `cupsWriteRequestData`;
    6. `cupsFinishDestDocument`.

    Any status other than `IPP_STATUS_OK` throws `std::runtime_error` carrying the destination and `cupsLastErrorString()`.
  - **Health:** a coroutine on the printer thread checks, notifies only on change, logs each change with its problem, then waits `health_interval`.
  - **Shutdown:** `shutdown()` stops the scope and joins like `GPhoto2Camera::shutdown`.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R CupsTests`, then `ctest --preset tsan -R CupsTests`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(devices): print through CUPS`.

---

### Task 5: The presentation screen

**Files:**
- Create: `Libs/GuestUi/PrintBlock.qml`, `Libs/GuestUi/Tests/tst_PrintBlock.qml`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, its source, `Libs/GuestUi/GuestWindow.qml`, `Libs/GuestUi/CMakeLists.txt`
- Test: the QtBridge view model test, `tst_PrintBlock.qml`

**Interfaces:**
- Consumes: `PrintOffer` and `GuestScreen::Presentation` (Task 2).
- Produces:
  - `GuestViewModel::Screen::Presentation` replaces `Preview`.
  - New properties, each with its own NOTIFY signal:
    - `bool printOffered` (an offer exists);
    - `int copies`;
    - `int maxCopies`;
    - `bool printSent`;
    - `int printConfirmMs`.
  - `PrintBlock.qml` has the properties `copies`, `maxCopies`, `sent` and `confirmMs`, and a `signal tapped()`.

- [ ] **Step 1: Write the failing tests.**
  - **View model test, `"the print offer reaches QML"`:** a state with `print = PrintOffer{2, 3, false, 4000ms}` gives `printOffered`, `copies == 2`, `maxCopies == 3`, `!printSent` and `printConfirmMs == 4000`. A state without an offer gives `!printOffered`.
  - **`tst_PrintBlock.qml`**, with `ShotStatus`'s test as the pattern, checks the label:
    - `copies 0` reads `"Tippe hier, um es zu drucken"`;
    - `copies 1` reads `"1 Abzug · Tippe für einen weiteren · Druck in 4 s"`;
    - `copies 2` reads `"2 Abzüge · Tippe für einen weiteren · Druck in 4 s"`;
    - `sent` with 2 copies reads `"2 Abzüge werden gedruckt …"`.

    A mouse click emits `tapped`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer --target QtBridgeTests GuestUiQmlTests -j 6 && ctest --preset developer -R "QtBridge|GuestUiQml"`. Expected: failures.
- [ ] **Step 3: Implement.**
  - **The seconds** count down with a QML `Timer`, restarted from `ceil(confirmMs / 1000)` whenever `copies` changes.
  - **A thin timer bar** runs a `NumberAnimation` over `confirmMs` on the same trigger.
  - **Layout:** on `Presentation`, `GuestWindow` shows `PreviewScreen` on the left two thirds and `PrintBlock` on the right third while `printOffered`. Without an offer, the preview stays full width.
  - **Tapping:** a `tapped` from the block calls `press()`.
  - **Codespell:** add any German word it flags to `.codespellrc`.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer -R "QtBridge|GuestUiQml"`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(ui): show the print offer`.

---

### Task 6: Printing in the app

**Files:**
- Modify: `Libs/Settings/Include/Pbox/Settings/PhotoboxConfig.hpp`, `Libs/Settings/Source/PhotoboxConfig.cpp`, `Libs/Settings/CMakeLists.txt` (links nothing new, because Sessions is already PUBLIC), `Apps/Photobox/main.cpp`, `Apps/Photobox/CMakeLists.txt`, `Apps/Photobox/Tests/ExpectStartWithBrokenSettings.cmake`, `Documentation/settings.md`
- Test: `Libs/Settings/Tests/PhotoboxConfig.test.cpp`, a new app test mode

**Interfaces:**
- Consumes: everything above.
- Produces:
  - `PrintRules printRules(const SessionSettings &session, const EventSettings &event);` in `PhotoboxConfig.hpp`.
  - `toPhotoboxConfig` builds `singleSession(printRules(…))` for single sessions and sets `plan.print = printRules(…)` for collages.

- [ ] **Step 1: Write the failing tests.**
  - `PhotoboxConfig.test.cpp`, `"sessions carry their print rules"`: a session with `print = PrintMode::Always`, `max_copies = 2` and an event `print_confirm_delay` of 7 s gives `PrintRules{Always, 2, 7s}`.
  - **App test mode `printer`:** box.json carries `"printer": {"destination": "ipp://127.0.0.1:9/ipp/print", "options": {}}`. The app must start cleanly and quit cleanly, as in mode `developer`. Add `printer` to the mode loop in `Apps/Photobox/CMakeLists.txt`, which registers it as `PhotoboxNext.printerSettings`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer -j 6 && ctest --preset developer -R "Settings2Tests|PhotoboxNext"`. Expected: failures.
- [ ] **Step 3: Implement.**
  - **Printer:** when `box().printer` is set, `main` creates an `AsioExecutor printer_thread{"printer"}` and a `CupsPrinter` from the box settings, and logs `"Printing to {}"`. Its pointer goes to `Photobox`.
  - **Shutdown order:** box, then printer, then camera. Each gets its own `ShutdownGuard` entry.
  - **Docs:** `Documentation/settings.md` explains in the "Printer" section what guests see in each print mode.
- [ ] **Step 4: Run tests.** Run `ctest --preset developer`, `ctest --preset asan` and `ctest --preset tsan`, then `nix flake check --option cores 6 --max-jobs 1`. Expected: all pass.
- [ ] **Step 5: Hand test with the user.**
  1. Run `nix shell nixpkgs#cups -c ippeveprinter -r off -n localhost -p 8631 -d /tmp/pbox-spool -k -f image/jpeg "Photobox Test"`.
  2. Add `"printer": {"destination": "ipp://localhost:8631/ipp/print", "options": {}}` to `/tmp/pbox-try/box.json`.
  3. Run `./build/developer/runtime/PhotoboxNext --data /tmp/pbox-try --camera fake`.
  4. Take a photo and tap the print block twice. The label counts, and after 4 s a JPEG appears in `/tmp/pbox-spool`.
  5. With a real CUPS printer, set its queue name instead and print once.
- [ ] **Step 6: Commit** `feat(app): print from the presentation screen`.
