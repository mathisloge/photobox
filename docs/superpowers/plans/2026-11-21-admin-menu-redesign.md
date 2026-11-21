# Admin Menu Redesign Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The admin menu becomes a touch-first tool in the box's paper look: it opens on the box's health, groups its pages in a side rail by when they are used, and saves each page on its own.

**Architecture:**
- **Look.** One StyleKit `PhotoboxStyle` styles every admin control. It is activated in `AdminOverlay.qml`, and only admin QML imports `Qt.labs.StyleKit`, so the guest screens stay as they are.
- **Shell.** A top bar and a rail replace the tab row. Every page is an `AdminPage`, which declares its title, its group, the device kinds whose Error it reflects and the settings fields it claims. The rail and the top bar only ask the pages.
- **Saving.** A generic `AdminSection` (QtBridge) holds one page's part of box.json or of the event. It saves a copy of the saved file with only its part put in, through `BoxController::applyBox` or `applyEvent`, and then reloads only its part. The models that hold the drafts today expose their sections. `AdminViewModel` becomes the coordinator: it implements the narrow `SectionHost` interface, knows the open page's section and nothing else, and guards leaving that page.
- **Status.** A guest warning gets an optional staff hint from the module that raises it. The admin bridge shows the current guest warnings with their hints, the camera's Error row says what to do, and the log moves behind a button.
- Until Task 10, the old menu-wide "Übernehmen" stays for pages that have no section yet, so the menu works after every task.

**Tech Stack:** C++26 with GCC 16, stdexec, Qt 6.12 / QML, Qt Labs StyleKit (technology preview, pinned by the flake), Qt Linguist (`lupdate`), Catch2, Qt Quick Test, CMake.

**Spec:** `docs/superpowers/specs/2026-11-21-admin-menu-redesign-design.md`

## Global Constraints

- **Colours:** paper `#F2E9DC`, ink `#2B1D17`, accent `#C2185B`, alarm `#C62828`, fixed. The alarm red is for red dots, devices in Error and the `"danger"` variation. The standard font at pixel size 20 (the spike's). No event colour and no event font in the menu.
- **Sizes:** every control at least 56 px high. Switch and check box indicators and slider handles at least 40 px. Spin box buttons 56 px wide. Rail entries 52 px, group headers 28 px, rail width 240 px, top bar 72 px. PIN pad keys 96 × 72 px. Colour swatches 56 px. The overlay has no padding of its own (pages bring their margins), Labels get no control padding, and the rail has spacing 0 and at most 8 px of vertical margin, so 11 entries and two headers fit under the top bar at 720 px.
- **Variations:** `"primary"` is the accent background with white text, for main actions. `"danger"` is the alarm text and border on the sheet colour, for removing a session, a target or a buzzer, and for problem texts. StyleKit's Button ignores `highlighted` in 6.12, so `StyleVariation.variations: ["primary"]` is the only way to mark a main action.
- **Imports:** every `Libs/AdminUi/*.qml` imports `Qt.labs.StyleKit` for its controls. A file that needs `Overlay` (or another attached type that StyleKit does not resolve) also imports `QtQuick.Controls as QQC` and uses it qualified. No file under `Libs/GuestUi` changes. Admin pages never import `Photobox.Bridge`, so their tests pass stubs. Every admin QML test, also the new ones, sets `StyleKit.style: PhotoboxStyle {}` on its `TestCase`.
- **Text with `&`:** a button's or delegate's text writes `&&` for `&` ("Sperren && schließen"). Labels and section labels keep the plain `&`.
- **Rail, in this order.** "Am Abend": `Status`, `Kamera`, `Drucker`, `Speicher`, `Buzzer & Licht`. "Vorbereitung": `Event`, `Sessions`, `Ablauf`, `Aussehen`, `WLAN & Download`, `Box`. The menu opens on Status.
- **Device kinds** are `DeviceKind`'s numbers: Camera 0, Printer 1, StorageTarget 2, Buzzer 3, CameraLight 4, PhoneDownload 5, LocalFolder 6. Pages declare them: Kamera `[0]`, Drucker `[1]`, Speicher `[2, 6]`, Buzzer & Licht `[3, 4]`, WLAN & Download `[5]`. Status shows a dot while any kind is in Error.
- **Claims** (field prefixes, matched as the field itself or followed by `.` or `[`): Kamera `camera`; Drucker `printer`; Speicher `storage`; Buzzer & Licht `esphome`; Event `name`, `date`, `current_event`; Sessions `sessions`; a session page `sessions[<its saved row>]`; Ablauf `countdown`, `preview_duration`, `print_confirm_delay`, `download_duration`, `shot_preview_duration`, `next_shot_timeout`, `capture_timeout`; Aussehen `theme`; WLAN & Download `wifi`, `phone_download`; Box `keep_photos_on_camera`, `admin_pin`. Anything else, such as `camera_recovery_timeout` or a syntax error without a field, goes to the top bar.
- **Sections:** label = page title, the session page `Session „%1“` (its saved name), the session list `Sessions`. `waitsForGuests` is true for Drucker, Speicher, Buzzer & Licht, WLAN & Download, Event, Ablauf, Aussehen, Sessions and the session page. It is false for Box (the camera takes that setting alone, `BoxController.cpp` `devicesOf()`) and Kamera (the values reach the camera at once).
- **Texts, exactly:**
  - Top bar: `Neue Sessions pausiert`, `Sperren & schließen`, `box.json konnte nicht gelesen werden`, `Die Datei dieses Events konnte nicht gelesen werden`, `Beim nächsten Speichern ersetzen`, `Bitte eine PIN festlegen`, `PIN festlegen`.
  - Save bar: `Geändert: %1`, `Gilt, sobald die Gäste fertig sind`, `Wartet, bis die Gäste fertig sind …`, `Verwerfen`, `Übernehmen`.
  - Leave dialog: `Änderungen an %1 übernehmen?`, buttons `Zurück`, `Verwerfen`, `Übernehmen`.
  - Status: `Das sehen die Gäste gerade`, `Die Gäste sehen gerade keine Warnung.`, `Geräte`, `Protokoll anzeigen`, `Schließen`.
  - Event: `Anderes Event …`, `Neues Event`, `Anlegen`, `läuft`.
  - Sessions: `Session hinzufügen`, `Zurück zu den Sessions`, page headers `Allgemein`, `Drucken`, `Collage`, `Buzzer`. A card's missing pick: `Buzzer „%1“ fehlt`. A missing pick in the picks: `%1 (fehlt)`.
  - Box: `Fotos auf der Kamera behalten`, `PIN ändern`.
  - Removing a used buzzer: one session `Session „%1“ nutzt diesen Buzzer. Sie zeigt ihn danach als fehlend, bis er auf ihrer Seite ersetzt oder entfernt wird.`, several `Die Sessions %1 nutzen diesen Buzzer. Sie zeigen ihn danach als fehlend, bis er auf ihren Seiten ersetzt oder entfernt wird.` (`%1` is each name in „…“, joined by `, `), buttons `Abbrechen` and `Entfernen` (danger).
  - Staff hints, in the warning's own translation context: `cups.no-paper` `Papier einlegen. Die Drucke kommen danach von selbst.`; `cups.problem` `Den Drucker prüfen: eingeschaltet, Kabel fest, Klappe zu. Die Drucke kommen danach von selbst.`; `storage.saves-failing` `Den Speicher prüfen: Steckt der USB-Stick, ist er voll? Bis dahin gehen neue Fotos verloren.`; `storage.low-space` `Bald Platz auf dem Speicher schaffen, sonst werden keine Fotos mehr gespeichert.`
  - The camera's Error detail: `Kamera aus- und wieder einschalten. Die Box findet sie danach von selbst.`
- **Every editing page** from Task 3 on gives its field captions as `FieldLabel`s with `changed: page.isChanged(<field>)`, shows its section's `SaveBar`, and looks its problems up with `page.problem(<field>)`.
- **No central knowledge.** The core never enumerates kinds or holds device pointer lists. `AdminViewModel` knows only the open page's section and never switches over pages or sections. The rail knows no kinds. Claims live in the pages. A section writes only box.json or only the event.
- Comments state intent in short real sentences and never join sentences with `;`. Public headers get Doxygen comments. Every new file starts with the three-line SPDX header. Unit tests are `<Name>.test.cpp`, QML tests are `tst_*.qml`. Commits follow Conventional Commits and carry no Claude co-author or attribution line.
- Instrument new paths with permanent `LOG_TRACE_L1` lines (off by default), through `DEFINE_LOGGER(admin)` in the new QtBridge files and `AdminViewModel.cpp`: a section's save starting and ending (label, changed fields, saved, problem count), a discard, the open section changing, a leave asked and answered, the guest warnings changing.
- Use `GuiTask` flows where they read better than callbacks (`stdexec::task` underneath, stops do not skip the next step). Prefer `stdexec::` over `exec::`, existing libraries over hand-written code.
- Load `qt-development-skills:qt-qml` for QML, `qt-development-skills:qt-ui-design` for the pages, and run `qt-development-skills:qt-cpp-review` on the QtBridge changes before each commit that touches them.
- Refactorings found along the way go into `docs/superpowers/refactorings.md` and the closing report, not into the change.
- Run every build and test command inside the dev shell: `nix develop -c <command>`. Build in `build/gate` (configure once with `nix develop -c cmake --preset developer -B build/gate -DQT_QML_GENERATE_QMLLS_INI=OFF` if it is missing, and again after Task 1's CMake change). Never delete `build/developer`, and do not edit the tree while a gate builds. Commit only on rc=0.
  - Build: `nix develop -c sh -c '(ulimit -v 7000000; cmake --build build/gate -j 2 --target <Target>)'`. Exit 137 is an out-of-memory kill, so retry that target.
  - Test: `nix develop -c ctest --test-dir build/gate -R '^<Target>' -j 18`. Do not set the `ulimit` around `ctest`.
  - Test targets this plan touches: `CoreTests`, `CupsTests`, `StorageTests`, `BoxTests`, `QtBridgeTests`, `AdminUiQmlTests`, `GuestUiQmlTests`. "All tests" means `nix develop -c ctest --test-dir build/gate -j 18` without `-R`.
  - A change to a shared header (`GuestWarning.hpp`, `AdminViewModel.hpp`, `AdminSection.hpp`) is built with the whole tree (`cmake --build build/gate -j 2` without `--target`) before the commit.
  - Sanitizers at the end (Task 11): `nix develop -c sh -c '(ulimit -v 7000000; cmake --build --preset tsan -j 2) && ctest --preset tsan -j 18'`, and the same with `--preset asan`. The tsan preset leaves the QML suites out. Count the tests, because `stopOnFailure` hides the rest of a run. The flake check is `nix flake check -L --cores 2 --max-jobs 1`.
- Layouts adapt to the bigger controls. Where an existing QML test fails only because a control grew, fix the layout, not the test's width.

## Review Focus

1. The idle lock fires while the leave dialog is open, or while "Übernehmen" waits for the guests. The menu closes, the open section is discarded, and when the save ends later it navigates nowhere. Reopening starts on Status without a dialog. Tests in Task 3: `"a lock while Übernehmen waits leaves nowhere"` (C++) and `test_the_idle_lock_closes_the_leave_dialog` (QML).
2. The operator taps another rail entry while the open page's own save still waits for the guests. The menu goes there at once and the earlier leave does not fire when the save ends. Any other running change, such as a new PIN or a camera write, still asks. Tests in Task 3: `"a leave asked while the open section saves goes at once"` and `"a new PIN being saved does not open the way out"`, and in Task 8 `"leaving Kamera while a value is on its way still asks"`.
3. Both top-bar banners and an unclaimed problem show at 1280 × 720. Every one of the 11 rail entries can still be reached. Test in Task 6: `test_every_rail_entry_can_be_reached_with_both_banners`.
4. The operator switches the event while a session page is open, or the session goes away. The Sessions page goes back to its list instead of showing a session that is gone. Test in Task 7: `test_a_session_that_is_gone_closes_its_page`.
5. The event folder fills up or the printer fails while the operator is on another page. The dot on Speicher or Drucker appears within a few seconds without visiting Status, because the event folder's row is only computed when the rows are read. Test in Task 2: `test_the_status_is_read_while_the_menu_is_open`.

---

### Task 1: The box look

**Files:**
- Create: `Libs/AdminUi/PhotoboxStyle.qml`, `Libs/AdminUi/Tests/tst_PhotoboxStyle.qml`, `Libs/AdminUi/Tests/PlainButton.qml` (imports only `QtQuick.Controls`, one `Button`)
- Modify: `CMakeLists.txt` (`LabsStyleKit` in the `find_package(Qt6 … COMPONENTS …)` list), `Libs/AdminUi/CMakeLists.txt` (`PhotoboxStyle.qml` in `QML_FILES`, `Qt6::LabsStyleKit` in the private links, the comment over the module says the menu has the box's own look)
- Modify: every `Libs/AdminUi/*.qml` (imports), `AdminOverlay.qml` (activation, font), `PinPad.qml`, `LockScreen.qml`, `FieldProblem.qml` and every admin `Label` with `color: "red"` (danger variation instead)
- Test: every `Libs/AdminUi/Tests/tst_*.qml` gets `StyleKit.style: PhotoboxStyle {}` on its `TestCase`, `tst_PinPad.qml`

**Interfaces:**
- Produces: `PhotoboxStyle.qml`, a `Style` with `property color paper`, `ink`, `accent`, `alarm` (values from Global Constraints), `readonly property real touch: 56`, `label { padding: 0 }` so Labels do not take the controls' padding, the `light` theme, and the variations `"primary"` and `"danger"`. Start from the spike's style (`/home/nixos/photobox/.superpowers/brainstorm/102236-1795258525/stylekit-spike/PhotoboxStyle.qml`) and raise the check box indicator to 40. `impl/FallbackStyle.qml` in the installed module lists every stylable property.
- Produces: `AdminOverlay` sets `StyleKit.style: PhotoboxStyle {}` and `font.pixelSize: 20`. `StyleKit.style` is application-wide, but only files that import `Qt.labs.StyleKit` are styled, so `GuestWindow.qml` stays untouched.
- Produces: `PinPad` keys at 96 × 72 with font pixel size 28.

- [ ] **Step 0: Note the start.** Run `git rev-parse HEAD` and write the hash into Task 11 Step 4 of this plan, so the guest check has its base.
- [ ] **Step 1: Write the failing tests.**
  - `tst_PhotoboxStyle.qml`, which sets `StyleKit.style: PhotoboxStyle { id: look }`:
    - `test_controls_are_big_enough`: a `Button`, `TextField`, `ComboBox` and `SpinBox` have `implicitHeight >= 56`. The `SpinBox` has `up.indicator.width >= 56`. A `Switch` and a `CheckBox` have `indicator.height >= 40`. A `Slider` has `handle.height >= 40`. An `ItemDelegate` has `implicitHeight` 52.
    - `test_a_plain_import_stays_unstyled`: a `PlainButton` has `implicitHeight < 56`.
    - `test_labels_get_no_control_padding`: a `Label` has `topPadding`, `bottomPadding`, `leftPadding` and `rightPadding` 0.
    - `test_the_box_colours`: `Qt.colorEqual(look.paper, "#F2E9DC")`, the same for `ink` `#2B1D17`, `accent` `#C2185B` and `alarm` `#C62828`.
  - `tst_PinPad.qml`: `test_the_keys_are_big_enough`. Every `key0` … `key9`, `keyDelete` and `keyOk` has `width >= 96` and `height >= 72`.
- [ ] **Step 2: Reconfigure `build/gate`, build `AdminUiQmlTests` and run it.** Expected: `tst_PhotoboxStyle` fails because `PhotoboxStyle` is not a type, and `test_the_keys_are_big_enough` fails.
- [ ] **Step 3: Implement as in Interfaces and Files.**
- [ ] **Step 4: Run `AdminUiQmlTests` and `GuestUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): give the menu the box's look with StyleKit`.

### Task 2: The navigation shell

The tab row goes. The menu-wide "Übernehmen / Verwerfen" row stays under every page but Status until the pages have sections.

**Files:**
- Create: `Libs/AdminUi/AdminPage.qml`, `Libs/AdminUi/AdminRail.qml`, `Libs/AdminUi/TopBar.qml`, `Libs/AdminUi/Tests/StubAdmin.qml` (add the QML files to `Libs/AdminUi/CMakeLists.txt`)
- Modify: `AdminOverlay.qml`, `PhotoboxStyle.qml` (the dot's `CustomControl`), every page file (its root becomes an `AdminPage`), `StatusPage.qml`, `StoragePage.qml`
- Modify: `Libs/QtBridge/Include/Pbox/Ui/DeviceStatusModel.hpp`, `Libs/QtBridge/Source/DeviceStatusModel.cpp`, `Libs/QtBridge/Include/Pbox/Ui/AdminViewModel.hpp`, `Libs/QtBridge/Source/AdminViewModel.cpp`
- Test: `Libs/AdminUi/Tests/tst_AdminOverlay.qml` (on `StubAdmin`), the page tests' stubs, `Libs/QtBridge/Tests/AdminViewModel.test.cpp`

**Interfaces:**
- Produces, in `DeviceStatusModel`: `Q_PROPERTY(QVariantList errorKinds READ errorKinds NOTIFY errorKindsChanged FINAL)`, the kind numbers with at least one row in Error, each once, in kind order. Emitted only when it changes.
- Produces, in `AdminViewModel`:
  - `Q_PROPERTY(QString eventName READ eventName NOTIFY settingsChanged FINAL)`, the saved event's name, so typing does not move the top bar.
  - `Q_PROPERTY(bool replaceBroken READ replaceBroken WRITE setReplaceBroken NOTIFY replaceBrokenChanged FINAL)`, the tick that lets the next save replace a broken file. `lock()` clears it. The invokables keep their `bool` parameters until Task 10, and QML passes `admin.replaceBroken`.
  - `Q_INVOKABLE void refreshStatus();` reads the device rows. `refreshLog()` reads only the log lines from now on.
- Produces, in `AdminPage.qml`: an `Item` whose content always sits in a `Flickable` with `interactive: scrolls`, its `default property alias content` pointing into the Flickable's `contentItem` (a `ColumnLayout` as wide as the page, with the page's own 16 px margins). A page with its own list view sets `scrolls: false` and fills the height. Above the content, a `ProblemList` (objectName `pageProblems`) lists the `admin.problems` the page claims, visible only when there are some, so a claimed problem whose field has no `FieldProblem` on the page still shows. The `FieldProblem`s next to existing fields stay.
  ```qml
  required property var admin
  property var menu: null                 // the overlay, for guard() and askNewPin()
  property string title
  property string group                   // qsTr("Am Abend") or qsTr("Vorbereitung")
  property var section: null              // its AdminSection, from Task 3 on
  property list<int> deviceKinds: []
  property list<string> claims: []
  property bool scrolls: true
  property bool editing: true             // false on Status, which stays usable during a save
  property bool deviceAlarm: deviceKinds.some(kind => admin.status.errorKinds.includes(kind))
  readonly property bool fieldAlarm       // a problem in admin.problems (and from Task 3 section.problems) it claims
  default property alias content
  function claimsField(field)             // true for a claim itself or the claim followed by "." or "["
  function problem(field)                 // admin.fieldProblems[field] ?? "" (Task 3 asks the section first)
  ```
  The content is `enabled: !(editing && admin.busy)`, so editing pages hold still as today.
- Produces, in `AdminRail.qml`: `required property list<Item> pages`, `property int current`, `signal chosen(int index)`. One `ItemDelegate` per page, objectName `"rail-" + page.objectName`, 52 px. A group header `Label` (objectName `railGroup`) before the first page of each group. Each entry has a dot (objectName `alarmDot`, visible on `page.deviceAlarm`) and a mark (objectName `problemMark`, visible on `page.fieldAlarm`). The dot is a `CustomControl` whose colour the style gives (`PhotoboxStyle`'s `readonly property int dotType`, the alarm red). The rail sits in a `Flickable` that only moves when its content is taller than the rail. Its column has spacing 0 and at most 8 px of vertical margin.
- Produces, in `TopBar.qml`: `required property var admin`, `required property list<Item> pages`, `signal closeAsked`, `signal pinAsked`. Children by objectName: `eventName` (`admin.eventName`), `pausedNote` (visible while `admin.unlocked`), `waitingNote` (`Wartet, bis die Gäste fertig sind …`, visible while `admin.waitingForGuests`, which replaces today's `waitingBanner` and covers switching and creating events), `lockAndClose`, `brokenBanner` with the tick `replaceBroken` bound to `admin.replaceBroken`, `pinBanner` with `setPin`, and `unclaimedProblems`, a `ProblemList` of the `admin.problems` no page claims, visible only when there are some. The banners and the list sit in a strip under the 72 px bar.
- Produces, in `AdminOverlay.qml`: the pages in rail order with the objectNames they have today (`statusPage`, `cameraPage`, `printerPage`, `storagePage`, `espHomePage`, `eventPage`, `sessionsPage`, `wifiPage`). `property int currentPage`, `function show(index)`, `function guard(action)` (runs `action` at once until Task 3), `function askNewPin()`. The Popup's `padding` is 0, so the top bar and the rail reach the edges and each page brings its own margins. Opening shows Status. A `Timer` (objectName `statusTimer`, 2 s, `triggeredOnStart`) calls `admin.refreshStatus()` while the menu is unlocked.
- Produces: until Task 4 and Task 6 move the fields, Kamera also claims `keep_photos_on_camera` and Event also claims the Ablauf and Aussehen prefixes, because those pages still hold them.
- Produces: `StatusPage` overrides `deviceAlarm: admin.status.errorKinds.length > 0` and sets `editing: false`. `StoragePage`'s timer calls `refreshStatus()`.
- Produces, in `Tests/StubAdmin.qml`: a `QtObject` with every property and function the overlay and the pages read, including `status.errorKinds`, `eventName`, `replaceBroken`, `refreshStatus()` (counts `statusReads`). Later tasks extend it. Page tests may keep their own small stubs and add what `AdminPage` reads.

- [ ] **Step 1: Write the failing tests.**
  - `tst_AdminOverlay.qml` on `StubAdmin`:
    - `test_the_menu_opens_on_status`: open, `currentPage` is 0 and `statusPage` is visible. Show another page, close, open again, and Status shows.
    - `test_the_rail_groups_the_pages`: the entries' objectNames in order are `rail-statusPage`, `rail-cameraPage`, `rail-printerPage`, `rail-storagePage`, `rail-espHomePage`, `rail-eventPage`, `rail-sessionsPage`, `rail-wifiPage`. The `railGroup` texts are `Am Abend` and `Vorbereitung`.
    - `test_each_rail_entry_shows_its_page`: replaces `test_each_tab_shows_its_page`.
    - `test_a_device_in_error_puts_a_dot_on_its_page_and_on_status`: `status.errorKinds = [1]`. The `alarmDot` of `rail-printerPage` and of `rail-statusPage` is visible, the one of `rail-cameraPage` is not. `[]` hides them all.
    - `test_a_problem_marks_the_page_that_claims_it`: `problems = [{file: "box.json", line: 0, field: "printer.destination", message: "x"}]`. Only `rail-printerPage`'s `problemMark` shows, and `unclaimedProblems` is hidden.
    - `test_a_problem_no_page_claims_shows_in_the_top_bar`: field `camera_recovery_timeout`. `unclaimedProblems` shows its message and no `problemMark` is visible.
    - `test_the_top_bar_names_the_event_and_the_pause`: `eventName` reads `Hochzeit` and `pausedNote` is visible.
    - `test_the_top_bar_says_when_a_change_waits_for_the_guests`: `waitingNote` is hidden, and visible with `waitingForGuests: true`.
    - `test_every_problem_is_listed_with_its_place` (rewritten): `problems` holds `{file: "events/a/event.json", line: 0, field: "camera.iso", message: "x"}` and `{file: "box.json", line: 3, field: "", message: "y"}`. On Kamera, `pageProblems` shows `x` with its file. `unclaimedProblems` shows `y` with `box.json` and line 3, and no other page's `pageProblems` shows either.
    - `test_row_problems_from_the_files_show_on_their_page`: one problem each at `storage[0].webdav.url`, `esphome[1].id`, `sessions[0].id`, `sessions[0].collage.slots[2]`, `printer.options.x` and `current_event`. Each shows in the `pageProblems` of Speicher, Buzzer & Licht, Sessions, Sessions, Drucker and Event, and `unclaimedProblems` is hidden.
    - `test_lock_and_close_closes_the_menu`.
    - `test_the_status_is_read_while_the_menu_is_open`: with the Drucker page showing, `statusReads` grows by at least 2 within 5 s (`tryVerify`).
    - The other existing cases keep their behaviour on the new layout.
  - `AdminViewModel.test.cpp`:
    - `"the status names the kinds in error"`: `rig.rig.fakes.built.back().printer->setHealth(DeviceHealth::Error)`, settle, and `status()->errorKinds()` contains 1. Back to Ok, and it does not.
    - `"the top bar names the saved event"`: `eventName()` is the saved name, and stays so after `eventFields()->setName("Neu")`.
    - `"the tick to replace a broken file goes with the lock"`.
    - `"the real models have the names the device pages use"` lists `errorKinds`, `eventName`, `replaceBroken`.
- [ ] **Step 2: Build `QtBridgeTests` and `AdminUiQmlTests` and run them.** Expected: compile errors on the new members, and the overlay tests fail.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Build the whole tree and run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): navigate the menu by a side rail`.

### Task 3: Sections and the leave guard, with Drucker

**Files:**
- Create: `Libs/QtBridge/Include/Pbox/Ui/AdminSection.hpp`, `Libs/QtBridge/Source/AdminSection.cpp`, `Libs/QtBridge/Include/Pbox/Ui/BoxPartSection.hpp`, `Libs/QtBridge/Source/BoxPartSection.cpp` (add all to `Libs/QtBridge/CMakeLists.txt`)
- Modify: `AdminViewModel.hpp/.cpp`, `AdminBoxModel.hpp/.cpp`
- Create: `Libs/AdminUi/SaveBar.qml`, `Libs/AdminUi/LeaveDialog.qml`, `Libs/AdminUi/FieldLabel.qml`
- Modify: `AdminPage.qml`, `AdminOverlay.qml`, `PrinterPage.qml`, `Tests/StubAdmin.qml`
- Test: `Libs/QtBridge/Tests/AdminSection.test.cpp` (add to `QtBridgeTests`), `AdminViewModel.test.cpp`, `Libs/AdminUi/Tests/tst_SaveBar.qml`, `tst_AdminOverlay.qml`, `tst_PrinterPage.qml`

**Interfaces:**
- Produces, in `AdminSection.hpp`:
  ```cpp
  /// Which file a section writes.
  enum class SettingsFile : std::uint8_t { Box, Event };

  class AdminSection;

  /// What a section needs from the menu. AdminViewModel is the one host. Lives on the GUI thread.
  class SectionHost : public QObject
  {
      Q_OBJECT
      QML_ANONYMOUS
    public:
      using QObject::QObject;
      /// The settings as last saved.
      virtual const SettingsSnapshot &saved() const = 0;
      /// True while a change runs or a value is on its way to the camera.
      virtual bool busy() const = 0;
      /// Whether the admin ticked replacing this file and it is broken.
      virtual bool replaces(SettingsFile file) const = 0;
      /// Saves box.json as the section's one change, unless another change runs. The section hears saveFinished().
      virtual void saveBox(AdminSection &section, BoxSettings box) = 0;
      /// Saves the event as the section's one change, unless another change runs. The section hears saveFinished().
      virtual void saveEvent(AdminSection &section, EventSettings event) = 0;
      /// Reads the files' own problems again, because a discard brings back rows whose problems were forgotten.
      virtual void reloadFileProblems() = 0;
      virtual void touch() = 0;
    Q_SIGNALS:
      /// The saved settings changed, so every section compares its draft again.
      void settingsChanged();
      void busyChanged();
      /// The tick to replace a broken file changed, so every section of that file is savable or not.
      void replaceBrokenChanged();
  };

  class AdminSection : public QObject
  {
      Q_OBJECT
      QML_ELEMENT
      QML_UNCREATABLE("Provided by the admin's models")
      Q_PROPERTY(QString label READ label NOTIFY labelChanged FINAL)
      Q_PROPERTY(bool changed READ changed NOTIFY changedChanged FINAL)
      /// The changed fields, named as problems name them, so the page marks them.
      Q_PROPERTY(QStringList changedFields READ changedFields NOTIFY changedChanged FINAL)
      Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)
      Q_PROPERTY(bool waitsForGuests READ waitsForGuests CONSTANT FINAL)
      /// The last save's problems, each a map of file, line, field and message.
      Q_PROPERTY(QVariantList problems READ problems NOTIFY problemsChanged FINAL)
      Q_PROPERTY(QVariantMap fieldProblems READ fieldProblems NOTIFY problemsChanged FINAL)
    public:
      AdminSection(QString label, SettingsFile file, bool waits_for_guests, SectionHost &host, QObject *parent = nullptr);
      QString label() const;
      bool changed() const;
      QStringList changedFields() const;
      bool busy() const;
      bool waitsForGuests() const noexcept;
      QVariantList problems() const;
      QVariantMap fieldProblems() const;
      SettingsFile file() const noexcept;
      /// Saves the part, unless a blocker stands. Nothing happens while it is unchanged.
      Q_INVOKABLE void apply();
      /// Takes back what was edited and the last save's problems. Does nothing while busy.
      Q_INVOKABLE void discard();
      /// The host's answer to this section's save. A save that changed the file reads the part again.
      void saveFinished(std::vector<SettingsProblem> problems, bool saved);
      /// True while this section's own save runs. The host sets it around the save.
      bool saving() const noexcept;
      void setSaving(bool saving);
      /// Problems point at rows by their place, so a change to the rows makes them wrong.
      void forgetProblemsWhere(const std::function<bool(const SettingsProblem &)> &wrong);
    Q_SIGNALS:
      void labelChanged();
      void changedChanged();
      void busyChanged();
      void problemsChanged();
      /// The draft was read again from what is saved, after a save that changed the file or a discard.
      void reloaded();
    protected:
      /// The part's fields that differ from saved. Empty when nothing changed.
      virtual QStringList differences(const SettingsSnapshot &saved) const = 0;
      /// Puts the part into a copy of the saved file and hands it to the host.
      virtual void save(const SettingsSnapshot &saved) = 0;
      /// Reads the part from what was saved.
      virtual void load(const SettingsSnapshot &saved) = 0;
      /// Takes back what was edited. The default is load().
      virtual void revert(const SettingsSnapshot &saved);
      /// Problems that stop a save before it starts. None by default.
      virtual std::vector<SettingsProblem> blockers() const;
      /// The draft changed, so changed and changedFields are read again.
      void draftChanged();
      void setLabel(QString label);
      SectionHost &host() noexcept;
  };
  ```
  - `changed()` is `not differences(host.saved()).empty() or host.replaces(file())`. A ticked broken file thus makes its sections savable without an edit, which keeps `"a broken box.json goes with the tick, even without an edit"`. Every section re-emits `changedChanged` on the host's `settingsChanged` and `replaceBrokenChanged`, and `busyChanged` on the host's `busyChanged`.
  - `discard()` calls `revert()`, clears its own problems, says `reloaded()`, then `host.reloadFileProblems()`. A save that changed the file calls `load()` and says `reloaded()`.
  - Constructors only connect signals. They never call a host virtual, because `AdminViewModel` is still being built when its models make their sections. `changed` and `changedFields` are computed when read.
  - Problem maps are built by one private helper that `AdminViewModel::problemsUpdated()` uses too.
- Produces, in `BoxPartSection.hpp`:
  ```cpp
  class AdminBoxModel;

  /// One page's part of box.json.
  struct BoxPart
  {
      /// Whether saving it waits for the guests, because it rebuilds the devices.
      bool waits_for_guests{true};
      /// Copies the part from the draft into a copy of the saved box.
      void (*copy)(const BoxSettings &draft, BoxSettings &into);
      /// The part's fields that differ, named as the page's FieldProblems name them.
      QStringList (*differences)(const BoxSettings &saved, const BoxSettings &draft);
      /// Brings back the saved values of this part and leaves the rest of the draft alone.
      void (AdminBoxModel::*reset)(const BoxSettings &saved);
  };

  class BoxPartSection : public AdminSection
  {
      Q_OBJECT
    public:
      BoxPartSection(QString label, BoxPart part, AdminBoxModel &draft, SectionHost &host, QObject *parent = nullptr);
  };
  ```
  It follows `AdminBoxModel::draftChanged`. `save()` copies the part into `saved.box` and calls `host.saveBox()`, so the PIN and every other part stay as saved.
- Produces, in `AdminBoxModel`: the constructor takes `SectionHost &host` after `DeviceStatusBoard &status`. `Q_PROPERTY(Pbox::Ui::AdminSection *printerSection READ printerSection CONSTANT FINAL)` and `void resetPrinter(const BoxSettings &saved)`. The printer part's fields are `printer` (on or off), `printer.destination` and `printer.options`. `reset()` calls every part's reset.
- Produces, in `AdminViewModel`, which now derives from `SectionHost` (its own `settingsChanged`, `busyChanged` and Task 2's `replaceBrokenChanged` declarations go, the base's are used):
  - `Q_PROPERTY(Pbox::Ui::AdminSection *openSection READ openSection WRITE setOpenSection NOTIFY openSectionChanged FINAL)`.
  - `Q_INVOKABLE bool requestLeave();` true while there is no open section, it is unchanged, or its own save runs (`openSection->saving()`). Any other running change, such as a new PIN, an event switch or a value on its way to the camera, does not open the way. A true answer also drops a leave that waits.
  - `Q_INVOKABLE void answerLeave(int answer);` 0 keeps everything. 1 discards the open section and says `leaveAllowed()`. 2 applies it and says `leaveAllowed()` once that save changed the file and left the section unchanged. A refused save, a busy refusal or a blocker drops the waiting leave and says nothing, so a later save from the bar does not leave the page.
  - `void leaveAllowed();` and `void openSectionChanged();` signals. `leaveAllowed()` is emitted last, after `saveFinished()`, `settingsChanged()` and `problemsUpdated()`, so the next page sees the saved state.
  - `saveBox`/`saveEvent` run through the same one-change-at-a-time path as today (`run()`), refused with `busyProblem()` given to the section. A started save clears `problems_` (the last menu-wide change's problems) and calls `section.setSaving(true)`. When the save ends: take the snapshot, set `saved_` to it, `setSaving(false)`, call `section.saveFinished(problems, saved)` where `saved` compares the written file as `finished()` does today, then `settingsChanged()` and `problemsUpdated()`, `camera_.refresh()` after a box change, and last the waiting leave.
  - `reloadFileProblems()` sets `saved_.problems` from `controller_.snapshot().problems` and calls `problemsUpdated()`.
  - `lock()` discards the open section, clears `problems_` and drops a waiting leave.
- Produces, in QML:
  - `SaveBar.qml`: `required property var admin`, `required property var page`. Children by objectName: `saveNote` (`Geändert: %1` with the label while changed, or `Wartet, bis die Gäste fertig sind …` while `section.busy` and `admin.waitingForGuests`), `guestNote` (`Gilt, sobald die Gäste fertig sind`, while changed, `waitsForGuests` and not waiting), `saveProblems` (a `ProblemList` of the section's problems the page claims or that have no field), `discardChanges` and `applyChanges` (`"primary"`), both enabled only while `section.changed && !section.busy`.
  - `LeaveDialog.qml`: a modal `Dialog` on `QQC.Overlay.overlay` with `property string label` and `signal answered(int answer)`. Its text is `Änderungen an %1 übernehmen?`, its buttons `leaveBack`, `leaveDiscard` and `leaveApply` (`"primary"`) answer 0, 1 and 2 and close it. `required property var admin`: `leaveDiscard` and `leaveApply` are disabled while `admin.busy`, because neither can act then.
  - `FieldLabel.qml`: a `Label` with `property bool changed` that shows a mark (objectName `changedMark`, accent) while changed.
  - `AdminPage`: a `SaveBar` (objectName `saveBar`) at the bottom while `section` is set. `problem(field)` asks `section.fieldProblems` first. `function isChanged(field)` reads `section.changedFields`. `fieldAlarm` also counts `section.problems`.
  - `AdminOverlay`: `guard(action)` runs `action` when `admin.requestLeave()` is true, otherwise keeps it and opens the `LeaveDialog` (objectName `leaveDialog`) with `admin.openSection.label`. An answer goes to `admin.answerLeave()`, and 0 drops the kept action. `leaveAllowed` runs and drops it. The rail's `chosen` and `lockAndClose` go through `guard()`. A `Binding` sets `admin.openSection` to the shown page's `section`. Closing the menu closes the dialog and drops the kept action. The old row shows only on pages without a section.
  - `PrinterPage`: `section: admin.box.printerSection`, `claims: ["printer"]`, `deviceKinds: [1]`, its captions are `FieldLabel`s.

- [ ] **Step 1: Write the failing tests.**
  - `AdminSection.test.cpp`, tagged `[admin][section]`, on `AdminRig`:
    - `"the printer section is changed after an edit and unchanged after a discard"`: `setPrinterEnabled(true)`, `setPrinterDestination("selphy")`. `changed()` is true and `changedFields()` contains `printer.destination`. `discard()`, and `changed()` is false and `printerEnabled()` is the saved value.
    - `"a printer save writes only the printer"`: edit `eventFields()->setCountdown(9)`, Wi-Fi on with SSID `Edited`, and the printer. `printerSection()->apply()`, settle. `snapshot().box.printer->destination == "selphy"`, `snapshot().box.wifi` is unchanged, `snapshot().event.countdown == 3s`. `eventFields()->countdown() == 9` and `box()->wifiSsid() == "Edited"`. The section is unchanged.
    - `"a refused printer save keeps the draft and shows its problems"`: printer on with destination `""`, apply, settle. `problems()` has a map with field `printer.destination`, `changed()` stays true and the destination stays `""`.
    - `"a save is refused while another runs"`: a guest session runs, so the first printer save waits. A second `apply()` adds the message `another change is still being applied, try again once it is done`, and `busy()` is true.
    - `"the tick makes a broken box.json savable without an edit"`: the setup of `"a broken box.json goes with the tick, even without an edit"`. `setReplaceBroken(true)` makes `printerSection()->changed()` true. Apply, settle, and `boxBroken()` is false.
    - `"ticking the replacement tells the sections"`: with a broken box.json, a `QSignalSpy` on `printerSection()`'s `changedChanged` counts at least one after `setReplaceBroken(true)`.
    - `"a section save clears the menu's last change problems"`: `setPin("12", false)`, settle, and `problems()` holds `admin_pin`. A printer save that starts clears it from `problems()`.
    - `"the lock clears the last change's problems"`: the same refused PIN, then `lock()`, and `problems()` has no `admin_pin`.
  - `AdminViewModel.test.cpp`, tagged `[admin][leave]`, with `openSection` set to the printer section:
    - `"leaving an unchanged page asks nothing"`: `requestLeave()` is true.
    - `"leaving a changed page asks"`: after an edit, `requestLeave()` is false and nothing is saved.
    - `"Zurück keeps everything"`: `answerLeave(0)`. No `leaveAllowed`, still changed.
    - `"Verwerfen discards and lets the menu go"`: `answerLeave(1)`. One `leaveAllowed` and unchanged.
    - `"Übernehmen lets the menu go once the part is saved"`: `answerLeave(2)`. No `leaveAllowed` before settling, one after, and the snapshot has the printer.
    - `"a refused save keeps the menu on the page"`: destination `""`, `answerLeave(2)`, settle. No `leaveAllowed`.
    - `"a refused Übernehmen, then a good save from the bar, stays on the page"`: destination `""`, `answerLeave(2)`, settle. Then destination `selphy` and `printerSection()->apply()`, settle. The snapshot has the printer and no `leaveAllowed` was said.
    - `"leaveAllowed comes after the saved state"`: a slot on `leaveAllowed` reads `printerSection()->changed()` false and `snapshot().box.printer` set.
    - `"a new PIN being saved does not open the way out"`: a printer edit, then `setPin("2468", false)`, and before settling `busy()` is true and `requestLeave()` is false.
    - `"the idle lock discards the open section"`: like `"the menu locks after a while without a touch"`, with a printer edit. Once locked, the section is unchanged.
    - `"a lock while Übernehmen waits leaves nowhere"`: a guest session runs, `answerLeave(2)`, `lock()`, then the session ends and everything settles. No `leaveAllowed`.
    - `"a leave asked while the open section saves goes at once"`: a guest session runs, `answerLeave(2)`, then `requestLeave()` is true. After the session ends and everything settles, no `leaveAllowed`.
    - `"the real models have the names the device pages use"` lists `openSection`, `printerSection` and the section's property names.
  - `tst_SaveBar.qml`, with a stub section and page:
    - `test_the_buttons_follow_changed`: both disabled while unchanged, enabled while changed, disabled while busy.
    - `test_the_note_says_what_changed_and_when_it_applies`: `saveNote` reads `Geändert: Drucker` and `guestNote` shows. With `waitsForGuests: false`, `guestNote` hides.
    - `test_a_waiting_save_says_so`: `busy` and `waitingForGuests` give `Wartet, bis die Gäste fertig sind …`.
    - `test_the_buttons_reach_the_section`: clicks count `apply()` and `discard()`.
    - `test_the_apply_button_is_primary`: `applyChanges.StyleVariation.variations` contains `"primary"`.
    - `test_only_the_page_s_problems_show`: of a problem at `printer.destination`, one at `sessions[0].name` and one without a field, `saveProblems` shows the first and the last.
  - `tst_AdminOverlay.qml`, with a stub printer section whose `changed` the test sets and a stub `requestLeave()` that returns `!openSection || !openSection.changed`:
    - `test_leaving_an_unchanged_page_asks_nothing`.
    - `test_leaving_a_changed_page_asks`: on Drucker, changed, tap `rail-cameraPage`. `leaveDialog` is open with `Änderungen an Drucker übernehmen?` and Drucker still shows.
    - `test_zurueck_stays`, `test_verwerfen_leaves` (the stub says `leaveAllowed` on 1), `test_uebernehmen_leaves_once_allowed` (answer 2 is recorded, the page moves only when the stub says `leaveAllowed`).
    - `test_lock_and_close_is_guarded`.
    - `test_the_dialog_s_answers_wait_while_the_menu_is_busy`: with the dialog open and `busy: true`, `leaveDiscard` and `leaveApply` are disabled and `leaveBack` is enabled.
    - `test_the_open_section_follows_the_page`: `openSection` is the printer section on Drucker and `null` on Status.
    - `test_the_idle_lock_closes_the_leave_dialog`: with the dialog open, `stubAdmin.unlocked = false`. The menu and the dialog close. Opening again shows Status and no dialog, and a later `leaveAllowed` moves nothing.
  - `tst_PrinterPage.qml`: `test_the_page_brings_its_section` (`section` is `box.printerSection` and `saveBar` exists), `test_a_changed_field_is_marked` (`changedFields: ["printer.destination"]` shows its `changedMark`), `test_a_problem_of_the_save_shows_at_its_field` (from `section.fieldProblems`).
- [ ] **Step 2: Build the whole tree.** Expected: compile errors, because `AdminSection.hpp` does not exist.
- [ ] **Step 3: Implement as in Interfaces.** Run `qt-development-skills:qt-cpp-review` on the QtBridge changes.
- [ ] **Step 4: Build the whole tree and run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass, the existing apply tests unchanged.
- [ ] **Step 5: Commit.** Message: `feat(admin): save the printer page on its own`.

### Task 4: Speicher, WLAN & Download and the Box page

"Fotos auf der Kamera behalten" moves from Kamera to the new Box page, which also changes the PIN.

**Files:**
- Modify: `AdminBoxModel.hpp/.cpp`, `StorageTargetModel` only if the section needs a change signal it lacks
- Create: `Libs/AdminUi/BoxPage.qml`
- Modify: `StoragePage.qml`, `StorageTargetRow.qml`, `WifiPage.qml`, `CameraPage.qml` (the switch goes), `AdminOverlay.qml` (`boxPage` last in the rail), `Tests/StubAdmin.qml`
- Test: `AdminSection.test.cpp`, `AdminBoxModel.test.cpp`, `Libs/AdminUi/Tests/tst_BoxPage.qml` (new), `tst_StoragePage.qml`, `tst_WifiPage.qml`, `tst_CameraPage.qml`, `tst_AdminOverlay.qml`

**Interfaces:**
- Consumes: `AdminSection`, `BoxPart`, `BoxPartSection` from Task 3.
- Produces, in `AdminBoxModel`: `storageSection` (`Speicher`, fields under `storage`), `networkSection` (`WLAN & Download`, fields under `wifi` and `phone_download`) and `boxSection` (`Box`, `keep_photos_on_camera`, `waits_for_guests = false`), each a `Q_PROPERTY(Pbox::Ui::AdminSection *… READ … CONSTANT FINAL)`. `resetStorage`, `resetNetwork` and `resetKeepPhotos` reset only their part. The storage section also follows the row model's inserts, removals and data changes, and on an insert or removal calls `forgetProblemsWhere()` for its own problems under `storage[`, as the coordinator does for the files' problems.
- Produces: `BoxPage.qml` (objectName `boxPage`, title `Box`, group `Vorbereitung`, `claims: ["keep_photos_on_camera", "admin_pin"]`). A `Switch` `keepPhotosOnCamera` and a `Button` `changePin` (`PIN ändern` while `admin.pinSet`, otherwise `PIN festlegen`) that calls `page.menu.askNewPin()`.
- Produces: `StoragePage` with `storageSection`, `deviceKinds: [2, 6]`, `claims: ["storage"]`. `WifiPage` with `networkSection`, `deviceKinds: [5]`, `claims: ["wifi", "phone_download"]`. The remove button of a target is `"danger"`.

- [ ] **Step 1: Write the failing tests.**
  - `AdminSection.test.cpp`:
    - `"a storage save writes only the targets"`: add a target with an address and turn Wi-Fi on. `storageSection()->apply()`, settle. The snapshot has the target and no Wi-Fi, and the draft keeps the Wi-Fi edit.
    - `"a network save writes only Wi-Fi and the download"`: the mirror case with an unsaved target.
    - `"the Box page saves keeping photos without rebuilding the devices"`: `setKeepPhotosOnCamera(true)`, `boxSection()->apply()`, settle. `snapshot().box.keep_photos_on_camera` is true, `rig.fakes.built.size()` is unchanged and `boxSection()->waitsForGuests()` is false.
    - `"a discard brings back the files' row problems"`: box.json has a target whose address is wrong, so `problems()` holds `storage[0].webdav.url` at load. Remove row 0, and the problem goes. `storageSection()->discard()`, and `problems()` holds it again.
    - `"a storage save's row problem goes when the rows shift"`: a refused storage save leaves `storage[1].webdav.url` in `storageSection()->problems()`. Remove row 0, and the section's problems are empty.
    - `"while one page's save waits, another page's save is refused"`: a guest session runs, so a storage save waits. `printerSection()->apply()` after a printer edit adds the busy message to the printer section, both sections are `busy()`, and once the session ends only the storage reached the snapshot.
  - `AdminBoxModel.test.cpp`: `"keeping photos on the camera is a box edit"` goes through `boxSection()`. `"a new PIN keeps unsaved Wi-Fi edits"` stays.
  - `tst_BoxPage.qml`: `test_the_keep_switch_edits_the_box` (moved from `tst_CameraPage`), `test_change_pin_asks_for_a_new_one` (the stub menu counts `askNewPin()`), `test_the_page_brings_its_section`.
  - `tst_StoragePage.qml` and `tst_WifiPage.qml`: `test_the_page_brings_its_section`.
  - `tst_CameraPage.qml`: `test_the_keep_switch_edits_the_box` goes, and `test_the_note_shows_only_for_a_camera_that_cannot_keep` stays.
  - `tst_AdminOverlay.qml`: the rail order ends with `rail-wifiPage`, `rail-boxPage`.
- [ ] **Step 2: Build `QtBridgeTests` and `AdminUiQmlTests` and run them.** Expected: compile errors on the new sections.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): save storage, network and box settings per page`.

### Task 5: Buzzer & Licht

The Buzzer save writes only box.json. Sessions keep their picks, so removing a buzzer a session uses warns first.

**Files:**
- Modify: `AdminBoxModel.hpp/.cpp`, `AdminSessionModel.hpp/.cpp`, `EspHomeModel.hpp/.cpp`, `AdminViewModel.cpp` (the two connections from the ESPHome model to the sessions go)
- Create: `Libs/AdminUi/RemoveBuzzerDialog.qml`
- Modify: `EspHomePage.qml`
- Test: `EspHomeModel.test.cpp`, `AdminSection.test.cpp`, `tst_EspHomePage.qml`

**Interfaces:**
- Consumes: `BoxPart`, `BoxPartSection` from Task 3.
- Produces, in `AdminBoxModel`: `buzzerSection` (`Buzzer & Licht`, fields under `esphome`) and `resetBuzzers`. It follows the ESPHome model's inserts, removals and data changes, and on an insert or removal forgets its own problems under `esphome[`.
- Produces, in `AdminSessionModel`: `Q_INVOKABLE QStringList sessionsUsing(const QString &buzzer_id) const;`, the names of the sessions whose triggers name it, in order.
- Removes: `AdminSessionModel::dropTrigger`, `AdminSessionModel::renameTrigger`, and `EspHomeModel`'s `removed` and `renamed` signals once nothing uses them.
- Produces: `EspHomePage` with `buzzerSection`, `deviceKinds: [3, 4]`, `claims: ["esphome"]`. `removeDevice` (`"danger"`) asks `admin.sessions.sessionsUsing(id)` and opens `RemoveBuzzerDialog` (objectName `removeBuzzerDialog`, `property var users`, `signal confirmed`) when the list is not empty. Otherwise it removes at once.

- [ ] **Step 1: Write the failing tests.**
  - `AdminSection.test.cpp`: `"a buzzer save leaves the sessions' picks alone"`. The saved event's session `Foto` picks `buzzer-1`. Remove `buzzer-1` from the draft, `buzzerSection()->apply()`, settle. `snapshot().event` equals the event before, `snapshot().box.esphome` has no `buzzer-1`, and `sessions()->sessions()[0].triggers` still holds it.
  - `AdminSection.test.cpp`: `"a buzzer save's row problem goes when the rows shift"`. A refused buzzer save leaves `esphome[1].url` in `buzzerSection()->problems()`. Remove row 0, and the section's problems are empty.
  - `EspHomeModel.test.cpp`: `"the sessions that use a buzzer are named"`. `sessionsUsing("buzzer-1")` is `{"Foto"}` and `sessionsUsing("nope")` is empty. `"removing a buzzer drops it from every session's triggers on apply"` and `"a session follows a buzzer renamed before it is saved"` go. `"discarding brings a removed buzzer back with its sessions"` becomes `"discarding brings a removed buzzer back"` on `buzzerSection()`.
  - `tst_EspHomePage.qml`:
    - `test_removing_a_buzzer_a_session_uses_asks_first`: the stub names `["Foto"]`. A click on `removeDevice` opens the dialog with `Session „Foto“ nutzt diesen Buzzer. Sie zeigt ihn danach als fehlend, bis er auf ihrer Seite ersetzt oder entfernt wird.`, and the row stays. `Entfernen` removes it.
    - `test_two_sessions_are_named`: `["Foto", "GIF"]` gives the plural text with `„Foto“, „GIF“`.
    - `test_removing_an_unused_buzzer_asks_nothing`.
    - `test_the_page_brings_its_section`.
- [ ] **Step 2: Build `QtBridgeTests` and `AdminUiQmlTests` and run them.** Expected: compile errors on `sessionsUsing` and `buzzerSection`.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Build the whole tree and run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): save the buzzers on their own and warn before removing a used one`.

### Task 6: Event, Ablauf and Aussehen

**Files:**
- Create: `Libs/QtBridge/Include/Pbox/Ui/EventPartSection.hpp`, `Libs/QtBridge/Source/EventPartSection.cpp`
- Modify: `AdminEventModel.hpp/.cpp`, `AdminViewModel.hpp/.cpp` (`event_` gets the host, `newEventProblem`)
- Create: `Libs/AdminUi/EventListPopup.qml`, `Libs/AdminUi/TimingPage.qml`, `Libs/AdminUi/LookPage.qml`
- Modify: `EventPage.qml` (only name, date and `Anderes Event …`), `ThemeFields.qml` (only if `LookPage` needs it), `AdminOverlay.qml` (the full rail), `Tests/StubAdmin.qml`
- Test: `AdminSection.test.cpp`, `AdminViewModel.test.cpp`, `tst_EventPage.qml`, `Libs/AdminUi/Tests/tst_TimingPage.qml` (new, the timing cases move here), `tst_ThemeFields.qml`, `tst_AdminOverlay.qml`

**Interfaces:**
- Consumes: `AdminSection`, `SectionHost` from Task 3, `guard()` from Tasks 2 and 3.
- Produces, in `EventPartSection.hpp`:
  ```cpp
  class AdminEventModel;

  /// One page's part of the event's own fields.
  struct EventPart
  {
      bool waits_for_guests{true};
      void (*copy)(const EventSettings &draft, EventSettings &into);
      /// The part's fields that differ, named as problems name them. It may ask the model, such as for a typed date.
      QStringList (*differences)(const EventSettings &saved, const AdminEventModel &draft);
      void (AdminEventModel::*reset)(const EventSettings &saved);
      /// What stops a save before it starts, or null for nothing.
      std::optional<SettingsProblem> (*blocker)(const AdminEventModel &draft){nullptr};
  };

  class EventPartSection : public AdminSection
  {
      Q_OBJECT
    public:
      EventPartSection(QString label, EventPart part, AdminEventModel &draft, SectionHost &host, QObject *parent = nullptr);
  };
  ```
  It follows `AdminEventModel::changed` and `dateProblemChanged`. `save()` copies the part into `saved.event` and calls `host.saveEvent()`.
- Produces, in `AdminEventModel`: the constructor `AdminEventModel(SectionHost &host, QObject *parent = nullptr)`. `detailsSection` (`Event`: `name`, `date`, and `date` while a typed date does not parse, blocked by that date problem), `timingSection` (`Ablauf`: the seven timings) and `lookSection` (`Aussehen`: `theme`), with `resetDetails`, `resetTimings` and `resetLook`.
- Produces: `EventPage` (objectName `eventPage`) with `detailsSection`, `claims: ["name", "date", "current_event"]`, and a button `otherEvent` (`Anderes Event …`) that opens `EventListPopup` (objectName `eventList`, full screen on `QQC.Overlay.overlay`). The popup lists the events as `ItemDelegate`s (objectName `"event-" + id`), the running one marked `läuft` and not tappable. A tap runs `page.menu.guard(() => admin.switchEvent(id, admin.replaceBroken))`. `newEventName`, `newEventDate` and `createEvent` (`Anlegen`) do the same for `createEvent`. A wrong new date shows under `newEventDate` (objectName `newEventDateProblem`, from `admin.newEventProblem`). The event list and the create row are disabled while `admin.busy`, and the top bar's `waitingNote` says when the switch waits for the guests. The popup closes when `admin.currentEvent` changes, and with the menu.
- Produces, in `AdminViewModel`: `Q_PROPERTY(QString newEventProblem READ newEventProblem NOTIFY newEventProblemChanged FINAL)`. `createEvent` with a date that does not parse sets it to `AdminEventModel::wrongDate()`'s message and no longer puts the problem into `problems_`, so the running event's date field stays clean. The next `createEvent`, a change of `currentEvent` and `lock()` clear it. The old note that unsaved changes are lost goes.
- Produces: `TimingPage` (objectName `timingPage`, title `Ablauf`) and `LookPage` (objectName `lookPage`, title `Aussehen`) with their sections and claims. The spin boxes keep their objectNames.

- [ ] **Step 1: Write the failing tests.**
  - `AdminSection.test.cpp`:
    - `"an Ablauf save leaves an unsaved name alone"`: `setName("Neu")` and `setCountdown(9)`. `timingSection()->apply()`, settle. `snapshot().event.countdown == 9s`, the saved name is unchanged, and `eventFields()->name() == "Neu"`.
    - `"a look save writes only the theme"`.
    - `"a date that does not parse keeps the Event page from saving"`: `setDate("2026-13-40")`. `detailsSection()->changed()` is true and `changedFields()` contains `date`. `apply()` saves nothing and the section's problems hold the field `date`. With it open, `answerLeave(2)` says no `leaveAllowed`.
  - `AdminViewModel.test.cpp`: `"a date that does not parse is never applied"` and `"an edited event is applied"` go through `detailsSection()`. The timing and look cases go through their sections.
  - `AdminViewModel.test.cpp`: `"a new event's wrong date shows at its own field"`. `createEvent("X", "2026-13-40", false)` sets `newEventProblem()`, `problems()` holds no `date`, and no event was created. `"a new event takes its date only in the form shown"` and `"a new event clears a date that does not parse"` check `newEventProblem()` instead of `problems()`.
  - `tst_EventPage.qml`:
    - `test_other_event_opens_the_full_screen_list`: `eventList` is visible and as wide as the window.
    - `test_switching_goes_through_the_guard`: the stub menu keeps the action. A tap on `event-b` calls no `switchEvent` until the test runs the kept action.
    - `test_creating_goes_through_the_guard`.
    - `test_the_list_marks_the_running_event`: `event-a` (running) says `läuft` and a tap does nothing.
    - `test_each_field_shows_its_own_problem`: for `name` and `date`.
    - `test_a_wrong_new_date_shows_under_the_new_date`: `newEventProblem: "x"` shows in `newEventDateProblem`, and the page's `date` problem stays empty.
    - `test_the_list_rests_while_a_change_runs`: with `busy: true`, the event delegates and `createEvent` are disabled.
  - `tst_TimingPage.qml`: `test_the_timings_write_their_properties` (the data-driven case moved from `tst_EventPage`), `test_each_field_shows_its_own_problem`, `test_the_page_brings_its_section`.
  - `tst_ThemeFields.qml`: `test_the_look_page_brings_its_section`.
  - `tst_AdminOverlay.qml`:
    - The rail order is the full list of Global Constraints.
    - `test_the_rail_fits_the_screen`: at 1280 × 720 without banners, the last entry's bottom is inside the window and the rail does not flick.
    - `test_every_rail_entry_can_be_reached_with_both_banners`: `boxBroken`, `pinSet: false` and an unclaimed problem. Every entry can be flicked into view and a tap on `rail-boxPage` shows the Box page.
- [ ] **Step 2: Build the whole tree.** Expected: compile errors, because `EventPartSection.hpp` does not exist.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Build the whole tree and run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): split the event into Event, Ablauf and Aussehen`.

### Task 7: Sessions as cards, each with its page

**Files:**
- Create: `Libs/QtBridge/Include/Pbox/Ui/SessionSections.hpp`, `Libs/QtBridge/Source/SessionSections.cpp`
- Modify: `AdminSessionModel.hpp/.cpp`, `AdminViewModel.cpp` (`sessions_` gets the host, `forgetProblemsWhere` also reaches the open section, and the sessions' `reloaded` reaches the collage model)
- Create: `Libs/AdminUi/SessionCard.qml`, `Libs/AdminUi/SessionPage.qml`
- Modify: `SessionsPage.qml`, `BuzzerPicks.qml`
- Test: `AdminSection.test.cpp`, `AdminViewModel.test.cpp`, `EspHomeModel.test.cpp`, `tst_SessionsPage.qml`, `Libs/AdminUi/Tests/tst_SessionPage.qml` (new, the row cases move here), `tst_BuzzerPicks.qml`

**Interfaces:**
- Consumes: `AdminSection`, `SectionHost` from Task 3, `guard()`.
- Produces, in `SessionSections.hpp`:
  ```cpp
  /// Which sessions the event has, and their order. A new one joins with its draft fields, the others keep their saved ones.
  class SessionListSection : public AdminSection
  {
      Q_OBJECT
    public:
      SessionListSection(AdminSessionModel &draft, SectionHost &host, QObject *parent = nullptr);
  };

  /// The fields of one session, found by its id. Without an id it never counts as changed.
  class SessionSection : public AdminSection
  {
      Q_OBJECT
      Q_PROPERTY(QString sessionId READ sessionId WRITE setSessionId NOTIFY sessionIdChanged FINAL)
    public:
      SessionSection(AdminSessionModel &draft, SectionHost &host, QObject *parent = nullptr);
      QString sessionId() const;
      void setSessionId(const QString &id);
    Q_SIGNALS:
      void sessionIdChanged();
  };
  ```
  The list's fields are `sessions` and `sessions[<row>]` for a new row. The session's fields are `sessions[<saved row>].<field>`. The session's label is `Session „<saved name>“`.
- Produces, in `AdminSessionModel`: the constructor takes `SectionHost &host`. `listSection` and `sessionSection` as `Q_PROPERTY(Pbox::Ui::AdminSection *… CONSTANT FINAL)`. `void resetOrder(const std::vector<SessionSettings> &saved)` takes the saved members and order and keeps each remaining session's draft fields. `void resetSession(const SessionSettings &saved)` resets that one row. `void reloaded()`, a signal said whenever either of its sections says `reloaded()`. `AdminViewModel` connects it to `CollageEditorModel::forgetAnswers`, so a preview or a slot list on its way does not land on a draft that was read again. Both sections forget their own problems under `sessions[` when rows are inserted, removed or moved.
- Produces, in `SessionsPage.qml` (objectName `sessionsPage`, `claims: ["sessions"]`, `scrolls: false`):
  - `property string openedSession: ""`, `function openSession(id)` and `function closeSession()`, both through `page.menu.guard()`.
  - `section` is `admin.sessions.listSection` while the list shows, and `admin.sessions.sessionSection` with its `sessionId` set while a session page shows.
  - `openedSession` goes back to `""` once no row has that id.
  - The list: one `SessionCard` per row (objectName `sessionCard`) with the name, a colour dot, the print mode (`Kein Druck`, `Auf Wunsch`, `Immer`), `Collage` for a collage, `missingBuzzer` for each pick not in `admin.box.buzzerIds`, `problemMark` for a problem under `sessions[<row>]`, and `moveUp`, `moveDown`, `removeSession` (`"danger"`, off for the last session). A tap on the card opens it. `addSession` (`Session hinzufügen`) under the list.
- Produces, in `SessionPage.qml` (objectName `sessionPage`): `backToSessions` (`Zurück zu den Sessions`), and the headers `Allgemein` (name, swatches with objectName `swatch` at 56 px, whose ring for the chosen colour takes the ink from the style through a `StyleReader`), `Drucken` (print mode, copies), `Collage` (`CollageEditor`) and `Buzzer` (`BuzzerPicks`). It claims `sessions[<row>]` and shows its section's `SaveBar`. Use a `Repeater` over `admin.sessions` that shows only the opened row, so the editors get their row's `model` as today.
- Produces, in `BuzzerPicks`: an unknown trigger reads `%1 (fehlt)` with the `"danger"` variation.

- [ ] **Step 1: Write the failing tests.**
  - `AdminSection.test.cpp`:
    - `"a session page saves only its session"`: two saved sessions. Edit both names in the draft, set `sessionId` to the first, apply, settle. The snapshot has the first new name and the second saved one, and the draft keeps the second edit.
    - `"the list saves the order and keeps the saved fields"`: move the rows and edit a name. `listSection()->apply()`, settle. The snapshot has the new order with the saved names, and the draft keeps the edited name.
    - `"a new session joins with its draft fields"`: `add()`. The list is changed, and after the save the snapshot has `session-1` named `Neue Session` (the first free number, because the default event has only `single`).
    - `"a session section without an id is never changed"`.
    - `"a session's label names it"`: `Session „Einzelfoto“`.
    - `"a list discard brings back the files' row problems"`: the saved event has a problem at `sessions[1].max_copies`. Move the rows, and the problem goes. `listSection()->discard()`, and `problems()` holds it again at `sessions[1]`.
  - `AdminViewModel.test.cpp`: `"a preview gets a new address each time and goes with a reload"` and `"a preview still on its way shows nothing after a discard"` reach the reload and the discard through `sessionSection()` instead of the menu-wide save.
  - `EspHomeModel.test.cpp`: `"a session's buzzers written from QML arrive as ids"` and `"a delegate reads a session's buzzers as a list"` build a plain `AdminSessionModel`, which now needs a host. They use `AdminRig`'s `admin.sessions()` instead.
  - `tst_SessionsPage.qml`:
    - `test_each_session_is_a_card`.
    - `test_down_and_up_move_a_session` and `test_remove_drops_a_session_but_never_the_last`, on the cards.
    - `test_a_card_opens_its_session_page_through_the_guard`.
    - `test_the_back_button_is_guarded`.
    - `test_the_list_and_the_session_page_bring_their_sections`.
    - `test_a_missing_buzzer_shows_on_its_card`: `buzzerIds: []`, triggers `["buzzer-9"]`, and `missingBuzzer` reads `Buzzer „buzzer-9“ fehlt`.
    - `test_a_problem_marks_its_card`: `sessions[1].name` marks the second card only.
    - `test_a_session_that_is_gone_closes_its_page`: open `a`, then the stub's model loses `a`. `openedSession` is `""` and the cards show.
  - `tst_SessionPage.qml`: the row cases moved from `tst_SessionsPage` (`test_a_row_offers_a_template_and_shows_the_collages_problems`, `test_a_sessions_buzzers_are_picked_from_the_boxs`, `test_a_trigger_shows_its_problem`, `test_a_long_collage_name_leaves_the_buttons_on_the_page`), plus `test_name_colour_print_and_copies_write_the_row`.
  - `tst_BuzzerPicks.qml`: `test_a_missing_buzzer_says_so` (`buzzer-9 (fehlt)`).
- [ ] **Step 2: Build the whole tree.** Expected: compile errors, because `SessionSections.hpp` does not exist.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Build the whole tree and run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): show sessions as cards with a page each`.

### Task 8: Kamera

**Files:**
- Create: `Libs/QtBridge/Include/Pbox/Ui/CameraSection.hpp`, `Libs/QtBridge/Source/CameraSection.cpp`
- Modify: `CameraPageModel.hpp/.cpp`, `AdminEventModel.hpp/.cpp` (`resetCamera` if `setCameraValues` does not serve), `AdminViewModel.hpp/.cpp` (the `applied` connection moves into the section, and `~AdminViewModel` disconnects the section too)
- Modify: `CameraPage.qml`
- Test: `CameraPageModel.test.cpp`, `tst_CameraPage.qml`

**Interfaces:**
- Consumes: `AdminSection`, `SectionHost` from Task 3, `AdminEventModel` from Task 6.
- Produces, in `CameraSection.hpp`: `class CameraSection : public AdminSection` with `CameraSection(CameraPageModel &camera, AdminEventModel &draft, SectionHost &host, QObject *parent = nullptr)`. Label `Kamera`, `waits_for_guests = false`, fields `camera.<id>`.
  - A value the camera took joins the draft's camera map.
  - `save()` puts the draft's camera map into `saved.event` and calls `saveEvent()`.
  - `load()` calls `camera.forgetChanges()` and puts the saved values in the draft.
  - `revert()` calls `camera.restore(saved.event.camera)` and puts the saved values in the draft.
  - `busy()` already includes `camera.writing()` through the host, so a save and a discard wait for the camera's answer as today. A camera write is not the section's own save, so `requestLeave()` still asks while one is on its way: the value lands in the draft when the camera answers.
  - Its constructor only connects to `CameraPageModel`'s `applied` and `writingChanged`. `~AdminViewModel` disconnects every connection from `camera_` to the section next to the `busyChanged` one it cuts today, because the camera ends its writes while the members go.
- Produces, in `CameraPageModel`: the constructor `CameraPageModel(CameraSettings *camera, AdminEventModel &draft, SectionHost &host, QObject *parent = nullptr)` and `Q_PROPERTY(Pbox::Ui::AdminSection *section READ section CONSTANT FINAL)`. `lock()` keeps putting the camera back for the guests.
- Produces: `CameraPage` with `admin.camera.section`, `deviceKinds: [0]`, `claims: ["camera"]`. The live view and the note on keeping photos stay.

- [ ] **Step 1: Write the failing tests.**
  - `CameraPageModel.test.cpp`:
    - `"a camera value makes the Kamera section changed"`: after the camera took a value, `section()->changed()` is true and `changedFields()` holds `camera.<id>`.
    - `"discard puts the camera back"` goes through `section()->discard()`, with its three `SECTION`s.
    - `"saving the camera stores its values with the event and nothing else"`: `setCountdown(9)` and a camera value, `section()->apply()`, settle. The snapshot has the value and `countdown == 3s`.
    - `"a value on its way to the camera holds back apply and discard"` goes through the section.
    - The lock cases stay as they are.
    - `"leaving Kamera while a value is on its way still asks"`: with the Kamera section open, a value the camera has not answered yet. `requestLeave()` is false, and stays false once the camera took the value, because the section is changed.
    - `"an admin that goes away during a camera write tells no one it is busy"` also covers the section: the camera's late answer reaches neither the admin nor `section()`, and the case runs clean under asan.
  - `tst_CameraPage.qml`: `test_the_page_brings_its_section`. The live view cases stay.
- [ ] **Step 2: Build `QtBridgeTests` and run it.** Expected: compile errors on `section()`.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Build the whole tree and run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: all pass.
- [ ] **Step 5: Commit.** Message: `feat(admin): save the camera values on their own`.

### Task 9: Status with staff hints

**Files:**
- Modify: `Libs/Core/Include/Pbox/Core/GuestWarning.hpp`
- Modify: `Libs/Devices/Cups/Source/PrinterState.cpp`, `Libs/Storage/Source/EventStorage.cpp`
- Modify: `Libs/QtBridge/Source/WarningText.hpp/.cpp`, `AdminViewModel.hpp/.cpp`, `DeviceStatusModel.cpp`
- Modify: `Libs/Box/Source/DeviceStatusBoard.cpp`, `Libs/Box/Include/Pbox/Box/DeviceStatusBoard.hpp` (the doc of `setCameraHealth`)
- Create: `Libs/AdminUi/LogView.qml`
- Modify: `StatusPage.qml`, `PhotoboxStyle.qml` (the status card's `CustomControl`), `Tests/StubAdmin.qml`
- Test: `Libs/Devices/Cups/Tests/PrinterState.test.cpp`, `Libs/Storage/Tests/EventStorage.test.cpp`, `Libs/QtBridge/Tests/WarningText.test.cpp`, `AdminViewModel.test.cpp`, `Libs/Box/Tests/DeviceStatusBoard.test.cpp`, `Libs/AdminUi/Tests/tst_StatusPage.qml` (new)

**Interfaces:**
- Produces, in `GuestWarning`:
  ```cpp
  /// What the staff can do about it, shown on the admin's status page. Optional.
  std::optional<WarningText> staff_hint{};
  ```
  It is marked with `PBOX_WARNING_TEXT` in the warning's own context, so lupdate finds it on the guest route.
- Produces: the four hints of Global Constraints on `cups.no-paper`, `cups.problem` (in `printerWarnings`), `storage.saves-failing` and `storage.low-space` (in `EventStorage::updateWarnings`).
- Produces, in `WarningText.hpp`: `QString warningText(const WarningText &text);`. The `GuestWarning` overload calls it with `warning.text`.
- Produces, in `AdminViewModel`: `Q_PROPERTY(QVariantList guestWarnings READ guestWarnings NOTIFY guestWarningsChanged FINAL)`, each a map of `id`, `text` and `hint` (empty without one), in the guests' order. It follows `GuestState::warnings` from the observer the view model already has, and is emitted only when the list changed.
- Produces: `DeviceStatusBoard::setCameraHealth` sets the camera row's detail to the camera hint in Error and clears it otherwise. `DeviceStatusModel::setRows` puts rows in Error first and keeps the board's order otherwise.
- Produces, in `StatusPage.qml`:
  - `Das sehen die Gäste gerade` with one card per guest warning (objectName `guestWarning`, its `text` and its `hint` under it), or `Die Gäste sehen gerade keine Warnung.` (objectName `noGuestWarning`).
  - `Geräte` with today's rows (objectName `statusList`). The cards and health marks take their colours from the style's card control.
  - `showLog` (`Protokoll anzeigen`) opens `LogView` (objectName `logView`, full screen on `QQC.Overlay.overlay`, with `Schließen`). The log list, its hold-still binding and its 2 s `refreshLog()` timer move into `LogView` and run only while it is open.

- [ ] **Step 1: Write the failing tests.**
  - `PrinterState.test.cpp`: `"each flag has its warning"` also checks each `staff_hint`'s context `CupsPrinter` and exact text.
  - `EventStorage.test.cpp`: `"low space raises a notice with the free space"` and `"failing saves raise only their warning"` check the hint's context `EventStorage` and exact text.
  - `WarningText.test.cpp`: `"a staff hint reads as its German source"`.
  - `DeviceStatusBoard.test.cpp`: `"a camera in error says how to bring it back"`. `setCameraHealth(Error)` gives the camera row the exact hint, and `Ok` clears it.
  - `AdminViewModel.test.cpp`:
    - `"the guest warnings reach the status with their hints"`: `rig.rig.fakes.built.back().storage->setWarnings({a saves-failing warning with its hint})`, settle. `guestWarnings()` has one map with that `id`, the guest text and the hint. The same set again emits nothing.
    - `"rows in error come first"`: the printer in Error comes before the camera row.
    - `"the real models have the names the device pages use"` lists `guestWarnings`.
  - `tst_StatusPage.qml`:
    - `test_guest_warnings_show_with_their_hints`: two stub warnings give two `guestWarning` cards with both texts.
    - `test_no_warning_says_so`.
    - `test_a_device_row_shows_its_detail`: the camera row in Error shows its detail.
    - `test_the_log_opens_full_screen`: a click on `showLog` makes `logView` visible and as wide as the window. `Schließen` closes it.
    - `test_the_log_is_read_only_while_it_shows`: the stub counts `refreshLog()` calls only while `logView` is open.
- [ ] **Step 2: Build the whole tree and run `CupsTests`, `StorageTests`, `BoxTests`, `QtBridgeTests`, `AdminUiQmlTests`.** Expected: compile errors on `staff_hint` and `guestWarnings`.
- [ ] **Step 3: Implement as in Interfaces.**
- [ ] **Step 4: Run all tests, and check the scan.** Run `nix develop -c cmake --build build/gate --target update_translations`. Expected: all tests pass. lupdate reports four more source texts, and `git status Libs/GuestUi/i18n` shows no change, because the hints have no plural forms.
- [ ] **Step 5: Commit.** Message: `feat(admin): lead the status with what guests see and what to do`.

### Task 10: The old menu-wide save goes

**Files:**
- Modify: `AdminViewModel.hpp/.cpp`, `AdminBoxModel.hpp/.cpp`, `AdminOverlay.qml`, `EventListPopup.qml`, `TopBar.qml`, `BoxPage.qml`, `Libs/AdminUi/CMakeLists.txt`, `Tests/StubAdmin.qml`
- Test: `AdminViewModel.test.cpp`, `AdminBoxModel.test.cpp`, `CameraPageModel.test.cpp`, `EspHomeModel.test.cpp`, `StorageTargetModel.test.cpp`, `tst_AdminOverlay.qml`, every page test that still stubs `apply(replace)`

**Interfaces:**
- Removes, in `AdminViewModel`: `apply()`, `discard()`, `applyBoxThenEvent()`, `Change::Event` and `Change::BoxThenEvent` with their branches in `finished()`, and `BoxDraft::Keep`. `switchEvent`, `createEvent` and `setPin` drop their `bool replace_broken` parameter and read `replaceBroken()`. Another event resets every draft.
- Removes, in `AdminBoxModel`: `changed()` and `adoptSavedEvent()` once unused.
- Removes, in `AdminOverlay`: the old row and its `BusyIndicator`.
- Produces, in `tst_AdminOverlay.qml`: the size walk.

- [ ] **Step 1: Move the tests that used the menu-wide save.** The behaviour the spec keeps moves to sections: field problems, broken files, the PIN pad, file import, the collage preview and the camera page's note.
  - `AdminBoxModel.test.cpp`: `"Wi-Fi edits apply with the next Apply"` goes to `networkSection()`. `"an event change alone rebuilds no device"` goes to `timingSection()`. `"the tick replaces a broken event together with a box edit"` becomes `"the tick replaces a broken event with an Ablauf save"`.
  - `AdminBoxModel.test.cpp`: the cases about a box and an event saved together go, because no save writes both any more. That is `"a box change that is refused leaves the event unsaved"`, `"a saved box keeps the event's edits when the event is refused"`, `"a box change and an event change apply together"`, `"a saved box with an old problem in the event still applies the new event"`, `"another event keeps what was typed for the box"` and `"a box that could not be saved stops the event too"`. The leave guard makes their states unreachable.
  - `AdminBoxModel.test.cpp`, the other users of `admin.apply()`, `admin.discard()` or `AdminBoxModel::changed()`: `"discard resets the box draft"` (through each box section's `discard()`), `"the PIN alone is no box change"` (after `setPin` no box section is changed), `"another event with no box edit rebuilds nothing more"`, `"a discard reads the saved printer's sizes again"` and `"choosing a paper writes its options"` (through `printerSection()`), and `"a broken box.json goes with the tick, even without an edit"` (through `printerSection()`, as Task 3's case).
  - `CameraPageModel.test.cpp`: the cases Task 8 left on the menu-wide save go through `camera()->section()`: `"a changed value reaches the camera and the event"`, `"a running change allows no new value"`, `"a value given right after a discard remembers the right one to go back to"`, `"a value the camera refuses joins nothing and says so"`, `"guests are never photographed with a value that was only tried"`, `"values go back in the order the camera gets them on a connect"` and `"without camera settings the page says so"`.
  - `EspHomeModel.test.cpp`: the fixture's apply helper (line 36) and `"devices apply with the next Apply and keep their ids from then on"`, `"a removed id is free again after the next apply"` and `"a device's problem goes with its row"` go through `buzzerSection()`. `"a trigger's problem goes when the session's buzzers change"` goes through `sessionSection()`.
  - `StorageTargetModel.test.cpp`: the fixture's apply helper (line 30) and `"targets apply with the next Apply and keep their ids from then on"`, `"a target's problem goes with its row"` and `"the password never shows as the row's text or in a problem"` go through `storageSection()`.
  - `AdminViewModel.test.cpp`: every remaining `admin.apply()` and `admin.discard()` goes through the section of the field it edits. That is at least `"problems come back to their fields"`, `"discard brings back the saved values"`, `"every problem comes back to its field"`, `"a refused change keeps the problems already shown"`, `"a row's problem is found by its row and the date comes first"`, `"each field's problem can be looked up by its name"`, `"a second change is refused while the first waits"`, `"a broken event file is replaced only on purpose"`, `"replacing a broken event without edits takes the banner away"`, `"a broken file stays shown after a change and a discard"`, `"sessions can be added, moved and removed"`, and the collage cases that save (`"picking a template makes the session a collage with all its slots"`, `"a slot can be left out and the order changed"`, `"the capture mode belongs to a collage"`, `"no template ends the collage"`, `"a saved collage reads its slots again and keeps the chosen ones"`).
  - `tst_AdminOverlay.qml`: `test_every_control_is_big_enough`. Show each rail page, a session page, the event list, the leave dialog and the new PIN pad. For every visible item, with `import QtQuick.Templates as T`:
    - `T.Button`, `T.TextField`, `T.ComboBox` and `T.SpinBox` have `height >= 56`.
    - `T.SpinBox` has `up.indicator.width >= 56`.
    - `T.Switch` and `T.CheckBox` have `indicator.height >= 40`.
    - `T.Slider` has `handle.height >= 40`.
    - The rail's `T.ItemDelegate`s are 52 high, and every item named `swatch` is at least 56.
- [ ] **Step 2: Build the whole tree and run `QtBridgeTests` and `AdminUiQmlTests`.** Expected: the moved tests pass, and `test_every_control_is_big_enough` fails wherever a control is still small.
- [ ] **Step 3: Remove as in Interfaces, and enlarge what the size walk found.**
- [ ] **Step 4: Build the whole tree and run all tests.** Expected: all pass. `grep -rnE 'admin\.apply\(|admin\.discard\(|box\(\)->changed\(|box_\.changed\(|\.apply\(overlay' Libs/AdminUi Libs/QtBridge` finds nothing.
- [ ] **Step 5: Commit.** Message: `refactor(admin): drop the menu-wide save`.

### Task 11: Gates and hand tests

- [ ] **Step 1: Run all tests in `build/gate`, then asan and tsan as in Global Constraints, then the flake check.** Expected: all green. Write down the test counts of each run.
- [ ] **Step 2: Run Doxygen as the flake check does.** Expected: no warning on the new headers.
- [ ] **Step 3: Run `qt-development-skills:qt-qml-review` over `Libs/AdminUi` and `qt-development-skills:qt-cpp-review` over the QtBridge changes.** Fix the high-confidence findings in a `fix(admin): …` commit, with the gates of Step 1 run again.
- [ ] **Step 4: Check that the guests are untouched.** Run `git diff --stat <hash from Task 1 Step 0> -- Libs/GuestUi`. Expected: nothing.
- [ ] **Step 5: Write the closing report** with the gates, the refactorings noted, and these hand tests for the user on the real 1280 × 720 touch screen:
  - Reach every control of every page with a finger, and read every page at arm's length.
  - Check that the 11 rail entries fit without banners, and that with the banners every entry stays reachable by scrolling the rail.
  - Take the paper out during an event with printing. Drucker and Status get a dot, and Status shows the guest text with `Papier einlegen …`.
  - Switch the camera off. Kamera and Status get a dot and the row says `Kamera aus- und wieder einschalten …`. Switch it on, and the dot goes.
  - Change the printer, tap another page, and answer each of the three buttons once.
  - Remove a buzzer a session uses. The warning names the session, its card shows the missing buzzer after the save, and its page lets the pick go.
  - Look at the primary and danger buttons and the paper colour on the real panel.
- [ ] **Step 6: Commit any doc changes.** Message: `docs: note the admin menu hand tests`.
