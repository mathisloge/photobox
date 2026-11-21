# Guest Warnings Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Devices define their own guest warnings, and the core shows them to guests without knowing any kind. The CUPS printer warns when it is out of paper or has another problem. The storage warnings move onto the same path, and the guest screen cycles through several warnings in one strip.

**Architecture:**
- **Core type.** A new Core header `GuestWarning.hpp` defines `GuestWarning`, its text, and a `WarningSource` interface. `Printer` and `PhotoStorage` inherit it.
- **Core.** `Photobox` follows the printer's and the storage's warnings, merges and orders them into `GuestState::warnings`, and hides the printer's warnings while no session prints.
- **Devices.** `CupsPrinter` sorts IPP reasons into its two warnings and shows one only after two checks in a row agree. `EventStorage` raises its low-space or failing-saves warning.
- **Qt and QML.** `GuestViewModel` translates each warning into a finished text. A generic `WarningStrip.qml` replaces `SpaceWarning.qml` and cycles through the list. Once it is in place, the old space path (`space_warning`, `checkSpace()`, `SpaceObserver`, the three space properties) goes away.

**Tech Stack:** C++26 with GCC 16, stdexec, libcups, Qt 6.12 / QML, Qt Linguist (`lupdate`), Catch2, Qt Quick Test, CMake.

**Spec:** `docs/superpowers/specs/2026-11-21-guest-warnings-design.md`

## Global Constraints

- The core and the device libraries stay Qt-free. The core never names a warning kind or switches over warning ids.
- Warnings never block a session or the guests. They only inform.
- Warning ids, importance and German source texts, exactly:
  - `cups.no-paper`, problem: `Der Drucker hat kein Papier mehr. Bitte sagt dem Personal Bescheid.`
  - `cups.problem`, problem: `Der Drucker hat ein technisches Problem. Bitte sagt dem Personal Bescheid.`
  - `storage.saves-failing`, critical: `Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid.`
  - `storage.low-space`, notice: `Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid.`
- Translation contexts: `CupsPrinter` for the printer's texts, `EventStorage` for the storage's.
- The storage raises at most one warning: failing saves win over low space. Unknown free space alone raises nothing. Low space is below `kLowSpaceBytes` (2 GB), in steps of `kFreeSpaceStep` (100 MB).
- Order: critical, then problem, then notice. Within one importance, the warning raised first comes first.
- Decimal values show with one decimal and a decimal comma (`1,4`), whatever the system locale.
- The strip shows each warning for 5 s, with a `1/2` counter while there are several.
- The printer's health check keeps its 10 s interval. A printer warning shows only once two checks in a row agree, and goes on the first check without it.
- A device's last warnings stay while the devices change. A new device's first report replaces them. A kind with no device after the change has its warnings dropped. From Task 4b on, `BoxController` does this by moving the channel from the old device to the new one.
- From Task 4b on, the core keeps no list of device kinds and no pointers to warning sources. It only hands out `WarningChannel`s. Who holds one is decided in the box layer.
- Comments state intent in short real sentences and never join sentences with `;`. New public headers need Doxygen comments. Every new file starts with the three-line SPDX header. Unit tests are `<Name>.test.cpp`. Commits follow Conventional Commits and carry no Claude co-author or attribution line.
- Instrument the new paths with permanent `LOG_TRACE_L1` lines (off by default), in the logger the file already uses: a warning set that changes in `Photobox`, `CupsPrinter` and `EventStorage`.
- Load `qt-development-skills:qt-qml` for QML, `qt-development-skills:qt-ui-design` for the strip, and `qt-development-skills:qt-cpp-review` for the QtBridge changes.
- Refactorings found along the way go into `docs/superpowers/refactorings.md` and the closing report, not into the change.
- Run every build and test command inside the dev shell: `nix develop -c <command>`. Build in `build/gate` (configure once with `nix develop -c cmake --preset developer -B build/gate -DQT_QML_GENERATE_QMLLS_INI=OFF` if it is missing). Never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Build: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target <Target>)'`. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `nix develop -c ctest --test-dir build/gate -R '^<Target>' -j 18`. Do not set the `ulimit` around `ctest`.
  - Test targets this plan touches: `CoreTests`, `SettingsTests`, `CupsTests`, `StorageTests`, `TestSupportTests`, `BoxTests`, `QtBridgeTests`, `GuestUiQmlTests`. "All tests" means `nix develop -c ctest --test-dir build/gate -j 18` without `-R`.
  - A change to a shared interface (`Printer`, `PhotoStorage`, `GuestState`) is built with the whole tree (`cmake --build build/gate -j 2` without `--target`) before the commit, so no override elsewhere is left behind.
  - Sanitizers at the end (Task 6): `nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'`, and the same with `--preset asan`. Count the tests, because `stopOnFailure` hides the rest of a run. The flake check is `nix flake check -L --cores 2 --max-jobs 1`.

## Review Focus

1. A device that publishes after the box shut down, or a channel dropped or moved while a publish runs on another thread. It must not reach the box, and a dropped channel's warnings must go. Tests in Task 4b (`WarningBoard.test.cpp`'s `"a channel used after the board is gone reaches nothing"` and `"publishing on another thread races neither a drop nor a close"`, and `Photobox.test.cpp`'s `"a channel used after the box is gone reaches nothing"`). Task 6's tsan run over `CoreTests` checks the threaded case.
2. The admin switches printing off for every session while "kein Papier" shows. The warning goes as soon as the new settings are saved, without waiting for the printer. Test in Task 4b (`"the printer warns only while a session prints"`).
3. A printer reason that shows up in one check only, or flaps every other check. It never reaches guests. Tests in Task 2 (`steadyWarnings`).
4. The shown warning is the last of several and goes away. The strip moves on to the first one and does not stay blank. Test in Task 5 (`test_the_last_shown_warning_going_away_wraps_to_the_first`).
5. A box whose system locale is English. Texts stay German and `1,4` keeps its comma. Test in Task 4 (`"warning values read German whatever the locale"`).

---

### Task 1: Guest warnings in the core

The new path runs beside the old space path. Nothing shows the warnings to guests yet.

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/GuestWarning.hpp` (add it to the header file set in `Libs/Core/CMakeLists.txt`)
- Modify: `Libs/Core/Include/Pbox/Core/Printer.hpp`, `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp`, `Libs/Core/Include/Pbox/Core/GuestState.hpp`
- Modify: `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`
- Modify: `Libs/Settings/Source/PhotoboxConfig.cpp`
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestPrinter.hpp`, `Libs/TestSupport/Source/TestPrinter.cpp`, `Libs/TestSupport/Include/Pbox/Testing/TestStorage.hpp`, `Libs/TestSupport/Source/TestStorage.cpp`
- Test: `Libs/Core/Tests/Photobox.test.cpp`, `Libs/Settings/Tests/PhotoboxConfig.test.cpp`

**Interfaces:**
- Produces, in `GuestWarning.hpp`:
  ```cpp
  enum class WarningImportance : std::uint8_t { Notice, Problem, Critical };

  /// A value the text fills in for %1, %2 and so on, in order.
  using WarningValue = std::variant<std::string, std::int64_t, double>;

  struct WarningText
  {
      /// The translation context, such as "CupsPrinter".
      std::string context;
      /// The German source text.
      std::string source;
      std::vector<WarningValue> values{};
      /// The count for plural forms (%n), when the text has them.
      std::optional<std::int64_t> count{};
      bool operator==(const WarningText &) const = default;
  };

  struct GuestWarning
  {
      /// Stable and unique, such as "cups.no-paper".
      std::string id;
      WarningImportance importance{WarningImportance::Problem};
      WarningText text;
      bool operator==(const GuestWarning &) const = default;
  };

  /// Gets the source's whole current set. Called on any thread.
  using WarningObserver = std::move_only_function<void(std::vector<GuestWarning>)>;

  /// A device that may ask guests to tell the staff about something.
  class WarningSource
  {
    public:
      /// Called once right away with the current set, then on every change, from any thread. An empty observer stops
      /// the calls. Once this returns, the old observer is not called again. The default has nothing to tell.
      virtual void setWarningObserver(WarningObserver observer);
    protected:
      ~WarningSource() = default;
  };

  /// Marks a text for lupdate, which reads it like QT_TRANSLATE_NOOP, and makes the WarningText.
  #define PBOX_WARNING_TEXT(translation_context, source_text) \
      (::Pbox::WarningText{.context = (translation_context), .source = (source_text)})
  ```
  The default `setWarningObserver` calls a non-empty observer once with an empty set, inline in the header. The macro's parameter names must not be `context` or `source`, because the preprocessor would replace the designators too. Both arguments must be string literals: lupdate silently skips a `constexpr` name. Say so in the macro's comment.
- Produces: `class Printer : public WarningSource` and `class PhotoStorage : public WarningSource`. Nothing else in them changes.
- Produces, in `GuestState`: `std::vector<GuestWarning> warnings{};`, most important first. `space_warning` stays until Task 5.
- Produces, in `PhotoboxConfig`: `bool prints{false};`, "Whether a session of the event prints, so the printer's warnings concern guests." `PhotoboxConfig.cpp` sets it when a session that made it into the config has `print != PrintMode::Off`.
- Produces, in `Photobox` (private, all on the core):
  - `followWarnings()` sets observers on `services_.printer` and `services_.storage`. `place` is a private two-value enum, printer and storage. Each place has a generation number that goes up on every follow and unfollow. Each observer captures its place's generation, only hops to the core with `onCore`, and calls `takeWarnings(place, generation, warnings)` there. `takeWarnings` ignores a stale generation. The old space path re-read `services_`, but warnings travel by value. Without the generation, a hop sent by an old device while `attachDevices()` unfollows it would land after the attach and leave its warning stuck.
  - `unfollowWarnings()` clears both observers and bumps both generations.
  - `mergeWarnings()` merges the storage's set with the printer's set (the printer's only while `config_.prints`), orders it as in Global Constraints, sets `state_.warnings`, and returns whether the list changed. It never publishes. The raise order is a counter given to an id when it first appears in its place, and forgotten when the id leaves.
  - `takeWarnings` stores the set and publishes only if `mergeWarnings()` returned true. It is the only caller that publishes because of warnings.
  - `applyConfig()` and `attachDevices()` call `mergeWarnings()` and keep their own single `publish()` as today. `applyConfig()` runs inside `returnToIdle()` during a handover, where `handing_over_` holds the Idle state back, and `configure()` publishes after it already.
  - The constructor calls `followWarnings()` next to `followSpace()`. `detachWhenQuiet()` calls `unfollowWarnings()` next to `unfollowSpace()` and keeps both sets. `attachDevices()` unfollows, takes the new services, drops the set of a place whose new device is `nullptr`, calls `mergeWarnings()`, publishes as today, then calls `followWarnings()`.
  - Rename `unfollowSpaceOnCore()` to `unfollowDevicesOnCore()`. Its hop calls `unfollowSpace()` and `unfollowWarnings()`.
- Produces: `TestPrinter::setWarnings(std::vector<GuestWarning>)` and `TestStorage::setWarnings(std::vector<GuestWarning>)`. Each tells the observer at once. Both get `setWarningObserver` overrides with the interface's rules, and `bool hasWarningObserver() const`.

- [ ] **Step 1: Write the failing tests** in `Photobox.test.cpp`, tagged `[photobox][warnings]`. Build warnings with a small helper in the test file, `warning(id, importance)`, whose text is `PBOX_WARNING_TEXT("Test", id)`. Configure the box with `prints = true` unless a test says otherwise.
  - `"a device that warns at start shows at once"`: the printer and the storage have warnings before the box is built, as in `"a disk that is low at start warns at once"`. Drive without any other call, and both show.
  - `"settings that hide a printer warning do not flash Idle during a handover"`: `prints = true` and a printer warning, with session `a` running. `configure()` with `prints = false`, then trigger session `b` so `a` makes way. Use `sawIdleSince` as the existing handover tests do. No Idle state was published, and once `b` runs the warning is gone.
  - `"device warnings reach guests in order"`: the storage sets a notice `s.low`, the printer sets a problem `p.paper`, then the storage sets a critical `s.fail` instead of `s.low`. Drive. `REQUIRE` ids `{"s.fail", "p.paper"}`.
  - `"within one importance the first raised comes first"`: the printer sets problem `p.b`, then the storage sets problem `s.a`. `REQUIRE` ids `{"p.b", "s.a"}`.
  - `"an unchanged set publishes nothing"`: set the same printer set twice, and the number of published states grows by one.
  - `"printer warnings follow whether a session prints"`: `prints = false` and a printer warning, so `warnings` is empty. `configure()` with `prints = true` while idle, and the warning shows. `configure()` with `prints = false`, and it goes. Storage warnings show throughout.
  - `"a source's last warnings stay while the devices change"`: following `"the last warning stays while the devices change"`. A printer and a storage warning, then detach. Both warnings stay and neither old device `hasWarningObserver()`. Attach a new storage with its own warning and no printer. `REQUIRE` only the new storage's warning.
  - `"a source that reports after the box is gone reaches nothing"`: like `"a storage that changes after the box is gone reaches nothing"`, with `setWarnings`.
  - `PhotoboxConfig.test.cpp`: `"the config says whether a session prints"`. Two sessions with `PrintMode::Off` give `prints == false`. One with `OnRequest` gives `true`.
- [ ] **Step 2: Build the whole tree.** Expected: a compile error, because `GuestWarning.hpp` is missing.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Run `CoreTests`, `SettingsTests`, `TestSupportTests`, `BoxTests`, `QtBridgeTests`.** Expected: all pass. The existing `[space]` tests and the `pendingTimers() == 0` checks pass unchanged.
- [ ] **Step 5: Commit.** Message: `feat(core): collect guest warnings from the devices`.

### Task 2: The printer raises its warnings

**Files:**
- Modify: `Libs/Devices/Cups/Include/Pbox/Devices/Cups/PrinterState.hpp`, `Libs/Devices/Cups/Source/PrinterState.cpp`
- Modify: `Libs/Devices/Cups/Include/Pbox/Devices/Cups/CupsPrinter.hpp`, `Libs/Devices/Cups/Source/CupsPrinter.cpp`
- Test: `Libs/Devices/Cups/Tests/PrinterState.test.cpp`, `Libs/Devices/Cups/Tests/CupsPrinter.test.cpp`

**Interfaces:**
- Consumes: `GuestWarning`, `WarningSource`, `PBOX_WARNING_TEXT` from Task 1.
- Produces, in `PrinterState`: `bool out_of_paper{false};` and `bool other_problem{false};`. `printerState()` sets `out_of_paper` for a counted reason that starts with `media-empty` or `media-needed`, and `other_problem` for any other counted reason, or for a stopped printer without one. A printer that stopped because it has no paper is only out of paper, so one empty tray gives guests one warning (recorded in the spec's calls). `health` and `problem` keep today's rules. The error paths in `CupsPrinter::check()` set `other_problem`.
- Produces, in `PrinterState.hpp`:
  ```cpp
  /// The guest warnings one check of the printer asks for: cups.no-paper, cups.problem, both or none.
  std::vector<GuestWarning> printerWarnings(const PrinterState &state);
  /// The warnings to show after a check: those of current that previous had too, or that are shown already.
  std::vector<GuestWarning> steadyWarnings(const std::vector<GuestWarning> &shown,
                                           const std::vector<GuestWarning> &previous,
                                           const std::vector<GuestWarning> &current);
  ```
  `steadyWarnings` compares by id and keeps `current`'s order and texts.
- Produces: `CupsPrinter::setWarningObserver` under `health_mutex_`. `report()` handles warnings **before** its early return on an unchanged state, because the second agreeing check is the same state as the first. It keeps the last check's warnings and the shown ones, and tells the observer only when the shown ones change.

- [ ] **Step 1: Write the failing tests.**
  - `PrinterState.test.cpp`: `"no paper is told apart"`. `printerState(kStopped, {"media-empty-error"})` has `out_of_paper` and not `other_problem`. The same for `{"media-needed"}`.
  - `PrinterState.test.cpp`: `"other reasons are a technical problem"`. `{"media-jam"}` and a stopped printer with `{"none"}` have `other_problem` and not `out_of_paper`. `{"media-empty-error", "door-open"}` has both.
  - `PrinterState.test.cpp`: `"hints raise no warning"`. `{"media-empty-warning"}` on an idle printer has neither flag, and `printerWarnings()` is empty.
  - `PrinterState.test.cpp`: `"each flag has its warning"`. `printerWarnings()` gives the ids, importance, context and exact texts of Global Constraints.
  - `PrinterState.test.cpp`: `"a warning needs two checks in a row"`. With `p` = the paper warning: `steadyWarnings({}, {}, {p})` is empty, `steadyWarnings({}, {p}, {p})` is `{p}`, `steadyWarnings({p}, {p}, {})` is empty, and `steadyWarnings({p}, {}, {p})` is `{p}`.
  - `PrinterState.test.cpp`: `"a flapping reason never shows"`. Feed `{p}`, `{}`, `{p}`, `{}` through `steadyWarnings` as `CupsPrinter::report` does, and every result is empty.
  - `CupsPrinter.test.cpp`: `"a printer that goes away warns guests"`. Like `"health follows the printer"` with `health_interval = 100ms`: the warnings are empty once the printer is Ok, and after `ipp.reset()` they become `{cups.problem}` within 2 s.
- [ ] **Step 2: Build and run `CupsTests`.** Expected: a compile error on the new members.
- [ ] **Step 3: Implement as in Interfaces, and update the existing whole-struct expectations in `PrinterState.test.cpp`,** which the defaulted `operator==` now compares with the flags:
  - `(kStopped, {"none"})`: `other_problem`.
  - The `media-empty-error` with `toner-low-report` case: `out_of_paper`.
  - `media-jam, door-open`: `other_problem`.
  - `offline-report`: `other_problem`.
  - The healthy cases: neither flag.
- [ ] **Step 4: Build the whole tree and run `CupsTests`, `BoxTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(cups): warn guests when the printer needs the staff`.

### Task 3: The storage raises its warnings

The storage tells both observers for now. Task 5 removes the space observer.

**Files:**
- Modify: `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Libs/Storage/Source/EventStorage.cpp`
- Test: `Libs/Storage/Tests/EventStorage.test.cpp`

**Interfaces:**
- Consumes: `GuestWarning`, `WarningSource`, `PBOX_WARNING_TEXT` from Task 1.
- Produces: `EventStorage::setWarningObserver`. `measureSpace()` works out the set: `storage.saves-failing` while saves fail, otherwise `storage.low-space` below `kLowSpaceBytes` with one `double` value, the free GB of the rounded step (`steps * kFreeSpaceStep / 1e9`), otherwise nothing. The current set lives under the warning observer's own mutex, not with `reported_`, because `setWarningObserver()` runs on the core and must hand the set over at once. `measureSpace()` compares and replaces the set under that lock, and tells the observer only when the set changed. An observer that throws is only logged, as with the space observer.

- [ ] **Step 1: Write the failing tests** in `EventStorage.test.cpp`, with the `Rig`'s `measure_space`, tagged `[storage][warnings]`.
  - `"low space raises a notice with the free space"`: 1'450'000'000 bytes free. The set is one `storage.low-space`, importance notice, context `EventStorage`, values `{1.4}`.
  - `"failing saves raise only their warning"`: a failing write with 1 GB free gives only `storage.saves-failing`, critical.
  - `"unknown space alone raises nothing"`: `measure_space` gives nothing, saves work, and the set is empty.
  - `"the set is told only when it changes"`: 1'500'000'000, then 1'500'000'123 after a keep, gives one call after the first.
  - `"a new warning observer hears the set at once"` and `"a cleared warning observer is not called"`.
- [ ] **Step 2: Run `StorageTests`.** Expected: a compile error.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Run `StorageTests`, `BoxTests`.** Expected: all pass, the space observer tests unchanged.
- [ ] **Step 5: Commit.** Message: `feat(storage): raise the space warnings as guest warnings`.

### Task 4: The Qt layer translates the warnings

**Files:**
- Create: `Libs/QtBridge/Source/WarningText.hpp`, `Libs/QtBridge/Source/WarningText.cpp` (add both to `Libs/QtBridge/CMakeLists.txt`)
- Modify: `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, `Libs/QtBridge/Source/GuestViewModel.cpp`
- Modify: `Libs/GuestUi/CMakeLists.txt` (`qt_add_translations`)
- Test: `Libs/QtBridge/Tests/WarningText.test.cpp` (add it to `QtBridgeTests`, with `target_include_directories(QtBridgeTests PRIVATE Source)` as `CupsTests` does, because the header is private), `Libs/QtBridge/Tests/GuestViewModel.test.cpp`

**Interfaces:**
- Consumes: `GuestState::warnings` from Task 1.
- Produces: `QString Pbox::Ui::warningText(const GuestWarning &warning);` It translates with `QCoreApplication::translate(context, source, nullptr, count or -1)`, then fills the values in one pass over the text: each `%1` … `%9` becomes the matching formatted value. Chained `arg()` calls would substitute a `%2` inside an earlier value again. Text goes in as it is. Whole numbers and decimals are formatted with `QLocale{QLocale::German}`, decimals with one decimal (`toString(value, 'f', 1)`).
- Produces, in `GuestViewModel`: `Q_PROPERTY(QVariantList warnings READ warnings NOTIFY warningsChanged FINAL)`. Each entry is a `QVariantMap` with `id` and `text`. It is emitted only when `state.warnings` changed. The space properties stay until Task 5.
- Produces, in `qt_add_translations`: `SOURCE_TARGETS PhotoboxGuestUi PhotoboxCupsPrinter PhotoboxStorage` and `LUPDATE_OPTIONS -tr-function-alias QT_TRANSLATE_NOOP+=PBOX_WARNING_TEXT`.

- [ ] **Step 1: Write the failing tests.**
  - `WarningText.test.cpp`: `"a warning reads as its German source"`. `cups.no-paper`'s text comes back unchanged.
  - `WarningText.test.cpp`: `"values fill the placeholders"`. `storage.low-space` with `{1.4}` reads `Speicher fast voll: noch 1,4 GB frei. Bitte sagt dem Personal Bescheid.`. A text `"%1 von %2"` with `{std::string{"a"}, std::int64_t{3}}` reads `a von 3`.
  - `WarningText.test.cpp`: `"warning values read German whatever the locale"`. With `QLocale::setDefault(QLocale{QLocale::English})`, `{1.4}` still gives `1,4`. Restore the default at the end.
  - `GuestViewModel.test.cpp`: `"device warnings reach the screens as one change"`, in the `Fixture`. `f.storage.setWarnings({<a low-space warning with 1.4>})`, settle. `warnings()` has one map with `id == "storage.low-space"` and the finished text, and `warningsChanged` fired once. The same set again fires nothing.
  - `GuestViewModel.test.cpp`: add `"warnings"` to `"the real model has the names the guest screens use"`.
- [ ] **Step 2: Build and run `QtBridgeTests`.** Expected: a compile error.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Run `QtBridgeTests`, and check the scan.** Run `nix develop -c cmake --build build/gate --target update_translations` before and after the CMake change. Expected: tests pass. lupdate reports four more source texts found, and `git status Libs/GuestUi/i18n` shows no change, because the new texts have no plural forms.
- [ ] **Step 5: Commit.** Message: `feat(ui): translate guest warnings for the screens`.

### Task 4b: Warning channels instead of followed devices

Added during the run (2026-11-21). The user ruled that Task 1's core is not generic: `Photobox` names its sources (`WarningPlace`), holds raw pointers to them, and knows the printing rule (`PhotoboxConfig::prints`). The spec's section "Warning channels" replaces that design. This task reworks the code of Tasks 1 to 3 onto channels. Behaviour for guests does not change.

**Files:**
- Create: `Libs/Core/Include/Pbox/Core/WarningBoard.hpp`, `Libs/Core/Source/WarningBoard.cpp`, `Libs/Core/Include/Pbox/Core/WarningSource.hpp` (add all three to `Libs/Core/CMakeLists.txt`)
- Modify: `Libs/Core/Include/Pbox/Core/GuestWarning.hpp`, `Libs/Core/Include/Pbox/Core/Printer.hpp`, `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp` (include `WarningSource.hpp`), `Libs/Core/Include/Pbox/Core/Photobox.hpp` (also drop the class comment that says the printer and the storage report their warnings), `Libs/Core/Source/Photobox.cpp`
- Modify: `Libs/Settings/Include/Pbox/Settings/PhotoboxConfig.hpp`, `Libs/Settings/Source/PhotoboxConfig.cpp`
- Modify: `Libs/Devices/Cups/Include/Pbox/Devices/Cups/CupsPrinter.hpp`, `Libs/Devices/Cups/Source/CupsPrinter.cpp`
- Modify: `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Libs/Storage/Source/EventStorage.cpp`
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestPrinter.hpp`, `Libs/TestSupport/Source/TestPrinter.cpp`, `Libs/TestSupport/Include/Pbox/Testing/TestStorage.hpp`, `Libs/TestSupport/Source/TestStorage.cpp`
- Modify: `Libs/Box/Include/Pbox/Box/BoxController.hpp`, `Libs/Box/Source/BoxController.cpp`, `Libs/Box/Tests/FakeDevices.hpp` (see the Box test step for its new knobs)
- Test: `Libs/Core/Tests/WarningBoard.test.cpp` (add it to `CoreTests`), `Libs/Core/Tests/Photobox.test.cpp`, `Libs/Devices/Cups/Tests/CupsPrinter.test.cpp`, `Libs/Storage/Tests/EventStorage.test.cpp`, `Libs/Box/Tests/BoxController.test.cpp`, `Libs/Settings/Tests/PhotoboxConfig.test.cpp`, `Libs/QtBridge/Tests/GuestViewModel.test.cpp`

**Interfaces:**
- Consumes: `GuestWarning`, `WarningText`, `WarningImportance`, `PBOX_WARNING_TEXT` from Task 1, unchanged.
- Produces, in `WarningBoard.hpp`:
  ```cpp
  /// Hears that a channel published a set, or nothing once the channel is gone. Called on the publisher's thread.
  using WarningDelivery = std::move_only_function<void(std::uint64_t channel, std::optional<std::vector<GuestWarning>>)>;

  class WarningChannel
  {
    public:
      /// A closed channel. Publishing into it does nothing.
      WarningChannel() = default;
      WarningChannel(WarningChannel &&) noexcept;
      WarningChannel &operator=(WarningChannel &&) noexcept;   // takes the old set back first
      ~WarningChannel();                                       // takes its set back
      /// Replaces this channel's whole set. Safe from any thread.
      void publish(std::vector<GuestWarning> warnings);
      bool open() const noexcept;
    private:
      friend class WarningBoard;
      WarningChannel(std::weak_ptr<Detail::WarningBoardState> board, std::uint64_t id);
      std::weak_ptr<Detail::WarningBoardState> board_;
      std::uint64_t id_{0};
  };

  class WarningBoard
  {
    public:
      explicit WarningBoard(WarningDelivery delivery);
      /// A new channel with an id no other channel had. Safe from any thread.
      WarningChannel open();
      /// From now on, channels deliver nothing. Once this returns, the delivery is not called again.
      void close();
  };
  ```
  `Detail::WarningBoardState` lives in `WarningBoard.cpp`: a mutex, the next id and the delivery. The board holds it in a `std::shared_ptr`. A channel locks its `weak_ptr`, then calls the delivery under the state's mutex, and does nothing if the state is gone or closed. A channel that was moved from is closed and takes nothing back.
  - `close()` resets the delivery under the mutex, and `~WarningBoard()` calls `close()`. Deliveries are serialized by that mutex.
  - The destructor and the move assignment are `noexcept` but call the delivery, which may allocate. They catch and log anything it throws. A self-move-assignment does nothing.
  - The header says in its comment that ordering relies on two rules: a device publishes while holding the mutex that guards its channel, and the receiver of the deliveries runs them in order (the core executor is a single FIFO thread).
- Produces: `WarningObserver` goes from `GuestWarning.hpp`, which keeps the plain types and the macro. `WarningSource` moves to the new `WarningSource.hpp`, which includes `WarningBoard.hpp`, so the headers do not include each other. It becomes:
  ```cpp
  /// Takes the channel to show warnings through, and hands back the one it had. The device publishes its current set
  /// into a new channel at once, then every change. A closed channel shows nothing. Safe from any thread.
  virtual WarningChannel useWarningChannel(WarningChannel channel);
  ```
  The default keeps nothing: it drops the given channel and returns a closed one.
- Produces, in `Photobox`:
  - `WarningChannel openWarningChannel();`, public and safe from any thread.
  - The box owns a `WarningBoard` whose delivery only hops to the core with `onCore` and calls `takeWarnings(channel, set)` there. A `std::nullopt` set erases the channel's entry.
  - `mergeWarnings()` orders all entries as in Global Constraints, with the raise order kept per channel and warning id. `takeWarnings` publishes only when the list changed.
  - `shutdown()` calls the board's `close()` before it waits for the scope, so no publish spawns into the scope afterwards.
  - Removed: `WarningPlace`, `PlaceWarnings`, the generations, `followWarnings()`, `unfollowWarnings()`, `keepWarnings()`, the warning steps in `attachDevices()`, `detachWhenQuiet()` and `applyConfig()`, and `PhotoboxConfig::prints`. `unfollowDevicesOnCore()` is named `unfollowSpaceOnCore()` again and only unfollows the space observer.
- Produces, in Settings: `bool prints{false};` moves from `PhotoboxConfig` to `PreparedEvent`, with the same rule and test.
- Produces, in `CupsPrinter` and `EventStorage`: `useWarningChannel` replaces `setWarningObserver`. The channel lives under the mutex that guarded the observer (`health_mutex_`, `warning_mutex_`). A new channel gets the current set at once. Every change is published into the held channel, while that mutex is held, so a take-back from another thread never races a publish. The throw-logging around the storage's publish stays. Before its first measurement, `EventStorage` publishes nothing into a new channel, so the warning it inherits stays until it knows better. Today a new storage clears the warning until `open()` has measured.
- Produces, in the test doubles: `TestPrinter::useWarningChannel`, `TestStorage::useWarningChannel` and `RecordingStorage::useWarningChannel`, each with `bool hasWarningChannel() const`. `setWarnings` publishes into the held channel.
- Produces, in `BoxController` (private):
  - Members `WarningChannel printer_warnings_` and `WarningChannel storage_warnings_` hold a channel only while no device holds it. A member `bool prints_` holds the last `PreparedEvent::prints`, updated next to `buzzer_sessions_` wherever `prepare` succeeded.
  - `routeWarnings()` is idempotent, so it may run after every settings change. For the storage and for the printer, each only if there is one in `devices_`:
    1. If the member is closed, take the device's channel back: `member = device->useWarningChannel({});`.
    2. If the device should hold a channel (the storage always, the printer while `prints_`), open one only if the member is still closed (`photobox_->openWarningChannel()`), then hand it over: `device->useWarningChannel(std::move(member))`. Handing back the same channel republishes the same set under the same id, so guests see nothing change.
    3. Otherwise drop the member, which takes the warnings back.
    A kind with no device in `devices_` has its member dropped.
  - It runs after `photobox_.emplace(...)` inside the constructor's `try`, after `configure()` in `applyEventNow()`, after `attachDevices()` in `replaceDevices()`, and in its error path before `throw;`, there with the last good `prints_`.
  - Before `replaceDevices()` shuts the old devices down, it takes their channels back into the two members, so the warnings stay while the devices change.
  - The gate follows saved settings: after `applyEventNow()` it moves at once, also while a session still runs on the old settings. The spec records this.

- [ ] **Step 1: Rewrite the tests for the new design.**
  - `WarningBoard.test.cpp`, tagged `[warnings][board]`, with a recording delivery:
    - `"a channel delivers its whole set"`
    - `"a dropped channel takes its set back"`: the delivery gets the channel's id with `std::nullopt`.
    - `"a moved channel keeps one identity"`: after a move, publishing on the target uses the same id, and the source is closed and delivers nothing when destroyed.
    - `"channels get ids of their own"`
    - `"a closed board delivers nothing"`: publish and drop after `close()`, and the delivery is not called.
    - `"a channel outliving its board does nothing"`: destroy the board, then publish and drop the channel.
    - `"a default channel is closed"`
    - `"a channel used after the board is gone reaches nothing"`
    - `"publishing on another thread races neither a drop nor a close"`: a `std::thread` publishes in a loop while the main thread moves the channel, drops it, then calls `close()`. After `close()` returns, the delivery is never called again. This case is what Task 6's tsan run over `CoreTests` checks.
  - `Photobox.test.cpp` `[warnings]`: keep `"device warnings reach guests in order"`, `"within one importance the first raised comes first"` and `"an unchanged set publishes nothing"`, now publishing through `photobox.openWarningChannel()`. Add `"a dropped channel takes its warnings off the screen"`, and `"a channel used after the box is gone reaches nothing"` (open, shut down, destroy the box, then publish and drop). `"a device that warns at start shows at once"`, `"printer warnings follow whether a session prints"`, `"settings that hide a printer warning do not flash Idle during a handover"`, `"a source's last warnings stay while the devices change"` and `"a source that reports after the box is gone reaches nothing"` go. The core has no such rules any more, and the Box tests below take them over.
  - `CupsPrinter.test.cpp` and `EventStorage.test.cpp`: the observer cases become channel cases on a test `WarningBoard`: `"a new warning channel hears the set at once"`, `"a closed channel hears nothing"`, `"handing over a channel returns the old one"`. The other Task 2 and Task 3 cases stay, recording from the board's delivery.
  - `FakeDevices.hpp` gets what these tests need. `RecordingStorage` becomes a warning source over its inner `TestStorage`, with `setWarnings`. `Built` gets `RecordingStorage *storage` for use while that set is live, and `bool storage_held_channel_at_shutdown`, written in `RecordingStorage::shutdown()`, because the old storage is destroyed during `replaceDevices()`. `FakeDevices` gets `bool with_printer{true}` and `std::vector<GuestWarning> storage_warnings`, which the next builds follow: no printer, and storages that start with those warnings.
  - `BoxController.test.cpp`, tagged `[box][warnings]`, with `ControllerRig`, recording every published guest state:
    - `"the printer warns only while a session prints"`: with every session's print mode off, `built.back().printer->hasWarningChannel()` is false. Apply an event with an on-request session, and it is true. Publish a printer warning, apply print off again, and the warning is gone from the guest state.
    - `"an event edit keeps one channel per device"`: with a printer warning showing, apply an event edit that keeps printing on. The guest state still has exactly one entry with that id, and no state was published for it.
    - `"warnings stay while the devices are replaced"`: the storage publishes warning `old`, then `fakes.storage_warnings = {new}` and `createEvent` replaces the devices. Every published state from the first with `old` up to the first with `new` has `old`, and the last state has only `new`. `storage_held_channel_at_shutdown` of the old set is false.
    - `"a printer that is gone takes its warnings along"`: the printer publishes a warning, then `fakes.with_printer = false` and `createEvent`. The warning is gone.
  - `PhotoboxConfig.test.cpp`: `"the config says whether a session prints"` checks `PreparedEvent::prints`.
  - `GuestViewModel.test.cpp`: the `Fixture` hands its `TestStorage` a channel from its `Photobox` after building it.
- [ ] **Step 2: Build the whole tree.** Expected: compile errors, because `WarningBoard.hpp` and `useWarningChannel` do not exist.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Build the whole tree and run all tests.** Expected: all pass, and the `[space]` cases are unchanged.
- [ ] **Step 5: Commit.** Message: `refactor(core): show device warnings through channels`.

### Task 5: The guest strip cycles, and the old space path goes

**Files:**
- Rename: `Libs/GuestUi/SpaceWarning.qml` to `Libs/GuestUi/WarningStrip.qml` (`git mv`, and in `Libs/GuestUi/CMakeLists.txt`)
- Modify: `Libs/GuestUi/GuestScreens.qml`
- Create: `Libs/GuestUi/Tests/tst_WarningStrip.qml`
- Modify: `Libs/GuestUi/Tests/tst_GuestFlow.qml`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/GuestViewModel.hpp`, `Libs/QtBridge/Source/GuestViewModel.cpp`, `Libs/QtBridge/Tests/GuestViewModel.test.cpp`
- Modify: `Libs/Core/Include/Pbox/Core/GuestState.hpp`, `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp`, `Libs/Core/Include/Pbox/Core/Photobox.hpp`, `Libs/Core/Source/Photobox.cpp`, `Libs/Core/Tests/Photobox.test.cpp`
- Modify: `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Libs/Storage/Source/EventStorage.cpp`, `Libs/Storage/Tests/EventStorage.test.cpp`
- Modify: `Libs/TestSupport/Include/Pbox/Testing/TestStorage.hpp`, `Libs/TestSupport/Source/TestStorage.cpp`

**Interfaces:**
- Consumes: `GuestViewModel::warnings` from Task 4.
- Produces, in `WarningStrip.qml` (objectName `warningStrip` where `GuestScreens.qml` places it):
  - `required property var theme`, `property var warnings: []`, `property int cycleInterval: 5000`.
  - `readonly property string shownId: d.shownId`, backed by a private `QtObject { id: d }` that the rules assign. The text is the shown warning's `text`. It looks as `SpaceWarning.qml` does today: one line, pulsing border, badge.
  - A `Label` with objectName `warningCounter` that reads `"%1/%2"` (shown place, count) and is visible only with two or more warnings.
  - `visible` while `warnings.length > 0`.
- Produces: the strip follows the shown warning by id. Keep the previous list's ids. On a change:
  - A new id: show `warnings[0]` and restart the timer.
  - The shown id is gone: show the first warning that came after it in the old order and is still there, otherwise `warnings[0]`, and restart the timer.
  - Otherwise, a changed text or another warning gone: keep the shown id and leave the timer alone.
  - The timer's `running` is bound to `warnings.length >= 2`. It moves to the next warning in order and wraps.
  - The same update runs from `Component.onCompleted`, because the screens may be built while warnings are already up.
- Produces, in `GuestScreens.qml`: the strip takes `root.guest.warnings`, and `reservedBottom` refers to it.
- Removes: `SpaceWarning` and `GuestState::space_warning`. `Photobox::checkSpace()`, `followSpace()`, `unfollowSpace()` and `unfollowSpaceOnCore()` with its call in `shutdown()`, and the `checkSpace()` call in `SessionHost::keep`. `SpaceObserver` and `PhotoStorage::setSpaceObserver`, so `PhotoStorage.hpp` keeps `kLowSpaceBytes`, `kFreeSpaceStep`, `freeBytes()` and `savesFailing()` for the admin status. The space observer in `EventStorage`. `TestStorage::setSpaceObserver` and `hasSpaceObserver` (`setFreeBytes` stays and tells no one). `GuestViewModel`'s `spaceWarning`, `freeGigabytes` and `savesFailing`.

- [ ] **Step 1: Write the failing tests.**
  - `tst_WarningStrip.qml`, with `cycleInterval: 100` and a stub theme. Warnings `a`, `b`, `c` as `{id, text}`:
    - `test_one_warning_shows_without_a_counter`
    - `test_several_cycle_in_order_and_wrap`: `a`, then `b`, then `c`, then `a`, with `tryCompare` on `shownId`. The counter reads `1/3`, `2/3`, `3/3`.
    - `test_a_new_warning_starts_again_from_the_top`: while `b` shows, the list becomes `[x, a, b]`. `shownId` is `x` at once.
    - `test_a_changed_text_updates_in_place`: while `b` shows, `b`'s text changes. `shownId` stays `b` and the text follows.
    - `test_another_warning_going_away_keeps_the_place`: while `b` shows, `a` goes. `shownId` stays `b` and the counter reads `1/2`.
    - `test_the_shown_warning_going_away_moves_on`: while `b` shows, `b` goes. `shownId` is `c`.
    - `test_the_last_shown_warning_going_away_wraps_to_the_first`: while `c` shows, `c` goes. `shownId` is `a`.
    - `test_no_warnings_hide_the_strip`
    - `test_a_strip_made_with_warnings_shows_the_first`: create the strip with `[a, b]` already set. `shownId` is `a` and the text is `a`'s.
  - `tst_GuestFlow.qml`: the stub gets `property var warnings: []` instead of the three space properties. The existing warning tests (size, clear of the idle buttons and the presentation blocks, every screen) find `warningStrip` and set one warning. `test_a_low_disk_is_announced_with_its_free_space` keeps its name and sets one stub warning with the text `Speicher fast voll: noch 1,4 GB frei. Bitte sagt dem Personal Bescheid.`. It checks that the strip is visible with that text, then clears the list and checks that it hides. `test_failing_saves_are_announced_even_without_a_known_space` becomes `test_failing_saves_are_announced` in the same way with the failing-saves text.
  - `GuestViewModel.test.cpp`: the two `[space]` cases go, and the name check lists `"warnings"` without the three space names.
  - `Photobox.test.cpp`: the `[space]` cases go. Their swap and after-shutdown cases live on in Task 4b's `[box][warnings]` and `[warnings]` cases. `EventStorage.test.cpp`: `"a cleared space observer is not called"` and `"a new space observer is called at once"` go. `"free space is measured after a write"` and `"free space is measured on a timer"` stay with only their observer and `calls` lines removed, because they are the only checks that `freeBytes()` stays fresh for the admin status. Task 3's cases stay.
- [ ] **Step 2: Build the whole tree and run `GuestUiQmlTests`.** Expected: `tst_WarningStrip` fails, because `WarningStrip` does not exist.
- [ ] **Step 3: Implement and remove as in Interfaces.**
- [ ] **Step 4: Build the whole tree and run all tests.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(guest): cycle the device warnings in one strip`.

### Task 6: Gates and hand tests

- [ ] **Step 1: Run all tests in `build/gate`, then asan and tsan as in Global Constraints, then the flake check.** Expected: all green. Write down the test counts of each run.
- [ ] **Step 2: Run Doxygen as the flake check does.** Expected: no warning on the new headers.
- [ ] **Step 3: Write the closing report** with the gates and these hand tests for the user:
  - Take the paper out of the SELPHY during an event with printing. Within about 20 s the guest screen shows `Der Drucker hat kein Papier mehr …`. If it shows the technical-problem text instead, note the reason CUPS reports (`lpstat -l -p`) so the rule can learn it.
  - Unplug the printer. The technical-problem text shows. Plug it back in, and it goes within about 10 s.
  - Switch printing off for every session and apply while a printer warning shows. It goes at once.
  - Fill the stick below 2 GB while the printer is out of paper. The strip cycles every 5 s with `1/2`.
- [ ] **Step 4: Commit any doc changes.** Message: `docs: note the guest warning hand tests`.
