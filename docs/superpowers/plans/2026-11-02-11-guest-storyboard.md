# Guest Storyboard Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Guests see the agreed storyboard, in each event's own look: a warm paper idle screen with the live view as a tilted instant photo, a move into full screen for the countdown, photos that drop onto a stack, a collage that assembles itself, and a presentation like a fresh print with two numbered blocks.

**Architecture:**
- **The core says what happens and the QML decides how it looks.** The core gains only facts the storyboard needs: the event's look, the last shots, where each collage slot lies, and how long until the next round. Every animation lives in `Photobox.Guest`.
- **The look belongs to the event.** `EventSettings` gets a theme, the box hands it on in `GuestState`, and `GuestViewModel` exposes it. No colour or font is written into a screen.
- **One live view.** A single `VideoOutput` in `LiveStage.qml` is what grows from instant photo to full screen, so the `Binding` on `liveView.videoSink` stays as it is and the camera page keeps working.
- **Animations never decide anything.** Every screen must be correct if its animation is cut short, because the core may move on at any moment. Each screen binds to the state and animates towards it.

**Tech Stack:** C++26 (GCC 16), stdexec, lunasvg (slot positions), Qt 6.12 Quick, Quick Controls, Multimedia (VideoOutput), Qt Linguist tools, Qt Quick Test, Catch2 3.

**Spec:** `docs/superpowers/specs/2026-10-31-core-rewrite-design.md`. The relevant sections are "Guest UI", "Box settings and events", "Printing" and "Admin menu". The agreed mockups are `.superpowers/brainstorm/92481-1793447992/content/storyboard.html` and `presentation-169.html`.

## Plan series

This is plan 11. Plans 1–10 are done. Plan 12 (parity) removes `Photobox/`, renames the app and the `*2` targets and adds Doxygen in CI. It also moves any asset that plan 11 still reads from the old tree, so plan 11 copies what it needs.

Notes from `later-plan-notes` folded in here: the event fields' split, plain text on guest buttons, the session row's overflow, the print block's height, the preview stack, plural forms, and the event page's theme.

## Global Constraints

- No Qt headers, types or link dependency in any library under `Libs/` except `Libs/QtBridge`, `Libs/GuestUi` and `Libs/AdminUi`.
- C++26 with GCC 16. No C++26 contracts. Reflection stays confined to `Libs/Settings/Source/Json.cpp`.
- One thread owns core state. Core code never locks. `GuestState` stays cheap to copy, and images are only referred to by id.
- All async work is owned by an async scope. No detached threads.
- Guests never see a technical error. A session in progress is never cut short by the admin. Counted copies always print.
- Session setting changes never affect a session in progress. Settings changes apply live without a restart.
- No `std::shared_ptr` for data ownership in public interfaces. An internal one needs a comment saying why. No nested conditional operators.
- `main.cpp` knows no device library by name, apart from the camera backends it already lists.
- Guest text is German source strings in `qsTr()`, translatable, with German shipped. Text from files, devices or settings is shown with `textFormat: Text.PlainText`, on guest screens with no exception.
- The admin keeps standard Qt Quick Controls with no custom styling. There is no on-screen keyboard.
- Comments explain intent, are real and easy sentences, are short, and never join sentences with `;`. Doc comments use Doxygen syntax.
- Commit messages follow Conventional Commits and carry no Claude co-author or attribution line.
- Tests are named `<Name>.test.cpp` and `tst_<Name>.qml`, and run through CTest and `nix flake check`.
- **Qt skills:** every step that writes Qt or QML loads the matching skill first: `qt-qml`, `qt-qml-test`, `qt-cpp-review` for bridge C++, `qt-cmake-project` for Qt CMake. Before each QML commit, run `qt-qml-review` and the module's `_qmllint` target, which reports no warnings.
- Builds on this machine run with at most 3 parallel jobs (`-j 3`, `--option cores 6 --max-jobs 1`).
- The Pi 5 is the reference for effects.

### Rules decided for this plan

These are for the user to confirm at plan review.

- **No Canvas Painter and no Lottie.** The spec leaves this to the builder and asks for them only "where they look clearly better". Every effect in the storyboard is a move, a turn, a scale or a fade of a photo, which Qt Quick does on the render thread. Packaging Canvas Painter into the overlay would cost a nix package for nothing the guests can see.
- **No shadow shaders.** A photo's shadow is a darker `Rectangle` behind it, because several `MultiEffect` passes on the idle screen cost more than they show.
- **The last shots are kept in memory only.** After a restart the idle screen starts with an empty table and fills up with the evening's next sessions. Loading them from the event folder would need a new path through the storage. Switching the event clears them.
- **"Idle timeout" from the spec's event page needs no new setting.** The print confirmation is the spec's own "short idle time" and is already on the page, and the menu's own idle lock is fixed at 5 minutes. This plan adds the other timings to the page.
- **The bundled script font is Great Vibes** (SIL OFL), copied from `Photobox/CollageSession/Tests/Assets/GreatVibes/` with its licence. An event may pick its own.
- **Only guest text gets translated.** The admin stays in German source strings, and the English problem messages from validation stay as they are.

## Review Focus

1. **The core moves on while an animation runs.** A session that fails, or a camera that goes away during the move to full screen or during the assembly. Expected: the screen is right at once, never stuck halfway, and nothing lies over the next screen.
2. **A photo that is no longer there.** The provider keeps a limited number of previews, so a shot on the table or the stack can be gone. Expected: that photo is simply not shown, with no empty frame and no warning for guests.
3. **An event's own look that does not work.** A font file that is missing or broken, and an event name or session names long enough to run off the screen. Expected: the bundled font is used, and the text is elided or wraps within the screen at 1280 × 720 and 1920 × 1080.
4. **A new event from one with collages and its own font.** Expected: the new event opens with working sessions and the same look, because it got its own copies of the files.
5. **Many sessions and none at all, with and without buzzers.** Expected: the buttons wrap and stay on the screen, and the buzzer hint only shows when a session has a buzzer.

---

### Task 1: The event's fields get a model of their own

No behaviour changes, apart from three more timings on the page.

**Files:**
- Create: `Libs/QtBridge/Include/Pbox/Ui/AdminEventModel.hpp`, `Source/AdminEventModel.cpp`.
- Modify: `AdminViewModel`, `Libs/QtBridge/CMakeLists.txt`, `Libs/AdminUi/EventPage.qml`, `Libs/AdminUi/AdminOverlay.qml`.
- Test: `Libs/QtBridge/Tests/AdminViewModel.test.cpp`, `Libs/AdminUi/Tests/tst_EventPage.qml`, `tst_AdminOverlay.qml`.

**Interfaces:**
- Produces `AdminEventModel : QObject` at `admin.event`, the way `CollageEditorModel` sits at `admin.collage`:
  - moved from `AdminViewModel`: `name`, `date`, `countdown`, `previewDuration`, `printConfirmDelay`, the date problem;
  - new: `downloadDuration`, `shotPreviewDuration`, `nextShotTimeout`, in whole seconds;
  - C++: `EventSettings draft() const`, `void reset(const EventSettings &saved)`, `void setCameraValue(const std::string &id, const std::string &value)`, `bool dateIsWrong() const`.
- `AdminViewModel` keeps `eventBroken`, the problems, apply and discard. `draft_` moves into the new model.

- [ ] **Step 1: Write the failing tests.** Update the existing tests that use `f.admin.setCountdown()` and friends to `f.admin.event()->…`. New: `"the other timings reach the event"`, and in `tst_EventPage.qml` that the three new SpinBoxes write their properties. Also the "names the pages use" test gains `event` and its properties.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** A move, like `CollageEditorModel`. Bounds on the new SpinBoxes follow `Validation.cpp`.
- [ ] **Step 4: Run the tests.** Run: `ctest --preset developer -j 6`. Expected: all pass.
- [ ] **Step 5: Commit** `refactor(ui): give the event's fields a model of their own`.

---

### Task 2: Each event has its own look, and a new event gets real copies

**Files:**
- Modify:
  - `Libs/Settings/Include/Pbox/Settings/Settings.hpp`, `Source/Validation.cpp`, `Source/SettingsStore.cpp`, `Source/PhotoboxConfig.cpp`;
  - `Libs/Core/Include/Pbox/Core/GuestState.hpp`, `Photobox.hpp`, `Source/Photobox.cpp`;
  - `Libs/Box/Include/Pbox/Box/BoxController.hpp`, `Source/BoxController.cpp`;
  - `AdminEventModel`, `AdminViewModel::importFile`, `GuestViewModel`;
  - `Libs/AdminUi/EventPage.qml`, `Libs/AdminUi/FilePickButton.qml`;
  - `Libs/GuestUi/CMakeLists.txt`, `REUSE.toml`.
- Create: `Libs/AdminUi/ThemeFields.qml`, `Libs/GuestUi/Theme.qml`, `Libs/GuestUi/Fonts/GreatVibes-Regular.ttf`, `Libs/GuestUi/Fonts/OFL.txt`.
- Test: `Libs/Settings/Tests/Validation.test.cpp`, `Json.test.cpp`, `SettingsStore.test.cpp`, `Libs/Core/Tests/Photobox.test.cpp`, `Libs/QtBridge/Tests/GuestViewModel.test.cpp`, `Libs/AdminUi/Tests/tst_ThemeFields.qml`, `Libs/GuestUi/Tests/tst_Theme.qml`.

**Interfaces:**
- Produces in `Settings.hpp`:
  ```cpp
  /// How an event looks to guests.
  struct EventTheme
  {
      Color paper{0xF2E9DC};
      Color ink{0x2B1D17};
      Color accent{0xC2185B};
      /// The script font for the event's name, relative to the event folder. Without one the box's own is used.
      std::optional<std::filesystem::path> title_font{};
      bool operator==(const EventTheme &) const = default;
  };
  ```
  `EventSettings::theme`. An old `event.json` without it gets these defaults.
- Produces in `GuestState.hpp`: `struct GuestLook { std::string event_name; std::uint32_t paper_rgb; std::uint32_t ink_rgb; std::uint32_t accent_rgb; std::string title_font; }`, with `title_font` an absolute path or empty, as `GuestState::look`. `PhotoboxConfig::look` carries it in.
- `SessionDescription` gains `bool has_buzzer`.
- `GuestViewModel` gains `eventName`, `paperColor`, `inkColor`, `accentColor`, and `titleFont` (a `QUrl`), each with a NOTIFY.
- `ImportPlace::Fonts`, copied to `<event>/fonts/`, is place `2` for `AdminViewModel::importFile`. `AdminEventModel` gains `paperColor`, `inkColor`, `accentColor` and `titleFont`.
- `Theme.qml` is a `QtObject`, not a singleton, because tests pass their own: `required property var guest`, and `readonly property color paper`, `ink`, `accent`, `readonly property string titleFamily`. Its `FontLoader` falls back to the bundled font when the event has none or `status === FontLoader.Error`.
- `ThemeFields.qml` shows each colour with Qt's `ColorDialog` (`DontUseNativeDialog`, closed when its button hides, like `FilePickButton`) and the font with a `FilePickButton` place 2.
- `SettingsStore::createEvent` copies the current event's `templates/` and `fonts/` folders into the new event before it writes `event.json`, and a failure removes the new folder, as it does today.

- [ ] **Step 1: Write the failing tests.**
  - `"the theme round-trips"` and `"an old event file gets the default look"` in `Json.test.cpp`.
  - `"a title font stays inside the event folder"`, which refuses `/x.ttf` and `../x.ttf`, in `Validation.test.cpp`.
  - `"a new event keeps working collages and its look"`: an event with `templates/a.svg`, a session naming it and `fonts/f.ttf`. After `createEvent` both files exist in the new folder, and `toPhotoboxConfig` reports no problems.
  - `"a new event survives a template folder that cannot be copied"`: nothing is left behind and the problem is reported.
  - `"the look reaches guests"` in `Photobox.test.cpp` and `GuestViewModel.test.cpp`. `"a session says whether it has a buzzer"`.
  - `tst_Theme.qml`: `"a missing font falls back to the bundled one"`, and that a colour change in the stub reaches `paper`.
  - `tst_ThemeFields.qml`: a picked colour writes the property, a copied font writes `titleFont`, and the dialog closes when the page hides.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** `Color` already reads and writes `"#RRGGBB"`. Fonts go in through `qt_add_qml_module`'s `RESOURCES`. Add a `REUSE.toml` annotation for `Libs/GuestUi/Fonts/**` with `OFL-1.1`, and `LICENSES/OFL-1.1.txt`.
- [ ] **Step 4: Run the tests.** Run: `ctest --preset developer -j 6`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(settings): give each event its own look and real copies of its files`.

---

### Task 3: What the storyboard needs to know

**Files:**
- Modify:
  - `Libs/Collage/Include/Pbox/Collage/CollageTemplate.hpp`, `Source/CollageTemplate.cpp`;
  - `Libs/Core/Include/Pbox/Core/GuestState.hpp`, `Photobox.hpp`, `Source/Photobox.cpp`;
  - `Libs/Sessions/Source/CollageSession.cpp`, `Source/Presenter.cpp`, `Include/Pbox/Sessions/CollageSession.hpp`;
  - `Libs/QtBridge/Source/PreviewImageProvider.cpp`, `GuestViewModel`.
- Test: `Libs/Collage/Tests/CollageTemplate.test.cpp`, `Libs/Sessions/Tests/CollageSession.test.cpp`, `Presenter` tests, `Libs/Core/Tests/Photobox.test.cpp`, `Libs/QtBridge/Tests/GuestViewModel.test.cpp`.

**Interfaces:**
- `CollageSlot` gains `SlotBox box`, with `struct SlotBox { double x; double y; double width; double height; }` in fractions of the template, so it holds for any drawing size. `CollageTemplate::aspect()` returns width over height.
- `SessionView` gains:
  - `std::vector<SlotBox> slot_boxes{}` and `double collage_aspect{0.0}`, set for a collage from its first shot on;
  - `std::chrono::milliseconds next_round_in{0}` and `std::uint64_t next_round_revision{0}`, set whenever the end timer restarts. The screen counts down on its own, as it does for `confirm_delay`.
- `GuestState` gains `std::vector<std::uint64_t> recent_preview_ids`, at most `kRecentShots = 5`, newest last: the presented image of each session that reached its presentation. `Photobox::configure` clears it when `PhotoboxConfig::event_id` changes. `PhotoboxConfig` gains that id.
- `PreviewImageProvider` keeps `kKeptPreviews{12}`: the five recent shots, and the shots and result of a running collage.
- `GuestViewModel` gains `recentShots` and `stackedShots` (`QStringList` of image addresses), `slotBoxes` (`QVariantList` of maps with `x`, `y`, `width`, `height`), `collageAspect`, `nextRoundMs` and `nextRoundRevision`.

- [ ] **Step 1: Write the failing tests.**
  - `"a slot knows where it lies"`: `two-slots.svg` gives the expected fractions, within 0.01, and a transformed slot in `transformed.svg` lies where it is drawn.
  - `"a collage says where its slots are"`: `SessionView.slot_boxes` follows the chosen order, not the document order.
  - `"the screen knows when the next round starts"`: `next_round_in` equals the longer of `preview_duration` and `download_duration` when sharing. A press adds a copy, restarts it and raises the revision.
  - `"the last shots are remembered"`: after 7 sessions, 5 ids, newest last.
  - `"a session that ended before its presentation leaves nothing"`.
  - `"another event starts with an empty table"`, and `"the same event keeps its table across a reconfigure"`.
  - `"twelve previews stay available"` for the provider, and that the thirteenth pushes out the oldest.
  - In `GuestViewModel.test.cpp`: each new property follows the state and notifies once per change.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** `getGlobalBoundingBox()` over the document's size gives the fractions. At `next_round_in`'s source, the end timer's duration is the one number both sides need, so `restartEndTimer` publishes it.
- [ ] **Step 4: Run the tests,** also under tsan: `ctest --preset tsan -j 3 -R "Collage|Sessions|Core|QtBridge"`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(core): tell guests' screens about shots, slots and the next round`.

---

### Task 4: The idle screen

**Files:**
- Create: `Libs/GuestUi/PaperBackground.qml`, `InstantPhoto.qml`, `LiveStage.qml`, `ShotsTable.qml`.
- Modify: `Libs/GuestUi/IdleScreen.qml`, `GuestWindow.qml`, `CMakeLists.txt`.
- Test: `tst_IdleScreen.qml`, `tst_ShotsTable.qml`, `tst_LiveStage.qml`.

**Interfaces:**
- `LiveStage.qml` holds the one `VideoOutput`, as `property alias videoSink`, and `property bool fullScreen`. Windowed, it is an instant photo, tilted by `-2.5` degrees in a white `#FFFDF8` frame. Full screen, it fills its parent, straight. `Transition` with `alwaysRunToEnd: false` of 500 ms, so a new state wins at once.
- `ShotsTable.qml`: `property list<string> shots`. One `InstantPhoto` per shot, in fixed places around the stage with fixed tilts from the mockup (`-8`, `-6`, `14`, `20`, `30` degrees), drifting slowly while `visible`. A photo whose `Image.status` is `Error` hides itself.
- `IdleScreen.qml` keeps its signals and `acceptsInput`, and gains `required property var theme`, `property list<string> shots`, `property bool anyBuzzer`.
  - The title uses `theme.titleFamily`, is one line, and shrinks with `fontSizeMode: Text.HorizontalFit` to `minimumPixelSize: 32`.
  - Session buttons go in a `Flow` limited to the screen's width, with their own `contentItem` of a `Label` with `textFormat: Text.PlainText` and `elide: Text.ElideRight`. A file that customises a control imports `QtQuick.Controls.Basic`.
  - The hint `qsTr("oder Buzzer drücken")` shows only while `anyBuzzer`.

- [ ] **Step 1: Write the failing tests.**
  - `tst_LiveStage.qml`: `"windowed it is a tilted photo"` (`rotation` -2.5, smaller than the parent), `"full screen it fills the parent, straight"`, `"a state change in the middle of the move wins"` (switch back before the transition ends, `tryCompare` the windowed end values).
  - `tst_ShotsTable.qml`: one photo per shot, `"a photo that is gone hides itself"`, nothing for an empty list.
  - `tst_IdleScreen.qml`: `"a long event name stays on the screen"`, `"markup in a session name is shown as text"`, `"twelve sessions wrap and stay on the screen"` at 1280 × 720, `"the hint follows the buzzers"`, and the existing tests still pass.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** Sizes are fractions of the screen, so 720p and 1080p look alike. Keep `idleScreen.videoSink` as the alias the `Binding` in `GuestWindow.qml` reads.
- [ ] **Step 4: Run the tests and lints.** Run: `ctest --preset developer -j 6` and `cmake --build --preset developer --target PhotoboxGuestUi_qmllint`. Expected: all pass, no warnings.
- [ ] **Step 5: Commit** `feat(guest): the idle screen on warm paper with the live view as an instant photo`.

---

### Task 5: From start to the stack of photos

**Files:**
- Create: `Libs/GuestUi/ShotStack.qml`.
- Modify: `Libs/GuestUi/GuestWindow.qml`, `CountdownOverlay.qml`, `ShotStatus.qml`, `PreviewScreen.qml`.
- Test: `tst_ShotStack.qml`, `tst_CountdownOverlay.qml`, `tst_ShotStatus.qml`, `tst_GuestFlow.qml`.

**Interfaces:**
- `LiveStage.fullScreen` follows `screen !== Idle`, and stays set for Countdown, Capturing, ShotPreview and WaitingForPress, so the next countdown already runs while a photo drops.
- `ShotStack.qml`: `property list<string> shots`, `property string big`. The newest photo shows big for `shot_preview_duration`, then shrinks and drops onto the stack in the bottom right corner. Each lies with its own small tilt, and only the newest four are drawn.
- `CountdownOverlay` and `ShotStatus` keep their properties and take colours from `theme`, with the storyboard's text: `qsTr("Bild %1 / %2")`.

- [ ] **Step 1: Write the failing tests.**
  - `tst_ShotStack.qml`: `"a new shot shows big and lands on the stack"`, `"only the newest four lie on the stack"`, `"a shot that is gone is left out"`.
  - `tst_GuestFlow.qml`, a `GuestWindow`-like harness on a stub guest: `"a session grows the photo to full screen"`, `"a session that ends during the move shows idle"` (set `Countdown`, then `Idle` right after, `tryCompare` `fullScreen` false and no overlay visible), `"a camera that goes away shows the waiting overlay over everything"`.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** Pull the screens out of `GuestWindow.qml` where it helps its size, so it only wires them together.
- [ ] **Step 4: Run the tests and lints.** Expected: all pass, no warnings.
- [ ] **Step 5: Commit** `feat(guest): grow the photo for the countdown and stack the shots`.

---

### Task 6: The collage assembles itself

**Files:**
- Create: `Libs/GuestUi/CollageAssembly.qml`.
- Modify: `Libs/GuestUi/GuestWindow.qml`.
- Test: `tst_CollageAssembly.qml`.

**Interfaces:**
- `CollageAssembly.qml`: `property list<string> shots`, `property var slotBoxes`, `property real aspect`, `required property var theme`. A paper sheet of `aspect`, centred, with one empty frame per box. The shots fly from the stack's corner into their boxes one after the other, 400 ms each, then stay. A small pulse runs until the screen changes, because a Pi may take longer than the flight. The text is `qsTr("Eure Collage entsteht …")`.
- It shows while `screen === Processing`.

- [ ] **Step 1: Write the failing tests.**
  - `"each shot lands in its box"`: after the flights, the n-th photo's rectangle matches the n-th box, within 2 px.
  - `"fewer shots than boxes leave the rest empty"`, as after a camera that stayed away.
  - `"no boxes shows only the text"`, so a stub or an old state never breaks it.
  - `"it hides at once when the result is ready"`, also in the middle of a flight.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and lints.** Expected: all pass, no warnings.
- [ ] **Step 5: Commit** `feat(guest): let the photos fly into the collage`.

---

### Task 7: The presentation, in the guests' language

**Files:**
- Create: `Libs/GuestUi/Presentation.qml`, `NumberedBlock.qml`, `NextRoundNote.qml`, `Libs/GuestUi/i18n/photobox_guest_de.ts`.
- Modify: `Libs/GuestUi/PrintBlock.qml`, `PhoneBlock.qml`, `PreviewScreen.qml`, `GuestWindow.qml`, `Libs/GuestUi/CMakeLists.txt`, the top `CMakeLists.txt`, `Apps/Photobox/main.cpp`, `Libs/GuestUi/Tests/main.cpp`.
- Test: `tst_PrintBlock.qml`, `tst_PhoneBlock.qml`, `tst_NextRoundNote.qml`, `tst_Presentation.qml`, `tst_Translation.qml`.

**Interfaces:**
- `Presentation.qml`: the result on the left, slightly tilted (`-1.5` degrees) in a white frame like a fresh print, on paper. On the right, the two `NumberedBlock`s stacked. A block that does not apply is hidden, and the result then takes the free room.
- `PrintBlock` gets a **fixed height**, whatever its state, so the codes beside it no longer resize. Its timer bar and copy cards take their place from the start.
- `NextRoundNote.qml`: `property int ms`, `property int revision`. Counts down from `ms` and restarts on `revision`. The text is `qsTr("Nächste Runde in %n s", "", seconds)`.
- `qt_add_translations` on `PhotoboxGuestUi` with `photobox_guest_de.ts`. All guest strings stay German source strings, and only `%n` forms need an entry. `main.cpp` installs the translator through a function in the bridge (`Pbox::Ui::installGuestTranslation(QCoreApplication &)`), so it names no file.

- [ ] **Step 1: Write the failing tests.**
  - `tst_Translation.qml`, with the translator installed in `Tests/main.cpp`: `"one copy and two copies read right"` on `qsTr("%n Kopien", "", 1)` and `2`, and the same for seconds.
  - `tst_PrintBlock.qml`: `"its height stays the same in every state"`, for 0 copies, counting and sent.
  - `tst_PhoneBlock.qml`: `"the codes keep their size while copies are counted"`, at 1280 × 720.
  - `tst_Presentation.qml`: `"without blocks the result takes the room"`, `"only the print block"`, `"only the phone block"`, numbered from 1 in each case.
  - `tst_NextRoundNote.qml`: counts down, restarts on a new revision, never shows below 0.
  - At both 1280 × 720 and 1920 × 1080: `"nothing runs off the screen"`, for both blocks showing.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** Run `lupdate` through the `update_translations` target and fill in the `.ts`.
- [ ] **Step 4: Run the tests and lints.** Expected: all pass, no warnings.
- [ ] **Step 5: Commit** `feat(guest): present the result like a fresh print, in the guests' language`.

---

## Hand test (with the user)

1. On the box: the idle screen looks like the mockup at the screen's real size, and the slow drift of the photos does not stutter.
2. Run a single photo and a four-photo collage: the move to full screen, the stack, the assembly and the presentation, also with a buzzer.
3. Unplug the camera during the move to full screen and during a countdown.
4. Give an event its own colours and font from a USB stick, then create a new event from it. Check that the colour dialog opens above the menu and can be used.
5. Leave the box running for an evening's worth of sessions and check the table and the memory use.
