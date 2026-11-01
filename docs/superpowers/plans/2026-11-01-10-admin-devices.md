# Admin Device Pages Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The operator sets up every device of the box from the admin menu: Wi-Fi and the download address, the printer with its paper, the ESPHome buzzers and light, the storage targets, the camera with live view, and collage templates picked from a USB stick with a preview. Every change applies live.

**Architecture:**
- **The box layer is edited like the event layer.** A new `AdminBoxModel` in the Qt bridge holds a draft copy of `BoxSettings`, and the device pages edit it. "Übernehmen" first applies the box draft through `BoxController::applyBox()`, then the event draft. Plan 9's detach/attach rebuild does the rest.
- **Everything that blocks runs on the controller's settings thread:**
  - listing CUPS queues;
  - browsing a USB stick and copying a file into the event;
  - reading a template's slots and rendering its preview.
  `BoxController` gets one sender per job, and the bridge posts the result back to the GUI thread, as it already does for changes.
- **New Qt-free pieces:**
  - `Libs/Box/FileBrowser`: browse roots, folder listing, import into a folder;
  - `Libs/Net/Interfaces`: the box's IPv4 addresses;
  - `Libs/Devices/Cups/Queues`: CUPS destinations and their paper sizes;
  - a resend and purge path in `Libs/Storage`.
- **New QML in `Photobox.Admin`:**
  - pages: Wi-Fi, printer, ESPHome, storage, camera;
  - the `FilePicker` popup;
  - the collage part of the sessions page.
  Each page binds to the bridge models and caches nothing.

**Tech Stack:** C++26 (GCC 16), stdexec, asio, libcups 2.4, lunasvg (collage), libjpeg-turbo, Qt 6.12 Quick, Quick Controls, Multimedia (VideoOutput), Qt Quick Test, Catch2 3.

**Spec:** `docs/superpowers/specs/2026-10-31-core-rewrite-design.md`. The relevant sections are:
- "Admin menu";
- "Box settings and events";
- "Printing";
- "Storage";
- "Phone download";
- "Camera";
- "ESPHome devices";
- "Sessions" (collage templates);
- "Testing".

## Plan series

This is plan 10. Plans 1–9 are done.
- **Plan 11, guest storyboard:** it also takes the event page's theme colours and fonts, and the idle timeout.
- **Plan 12, parity.**

The later-plan notes that concern devices are folded in here, each in the task that owns its code.

## Global Constraints

- No Qt headers, types or link dependency in any library under `Libs/` except `Libs/QtBridge`, `Libs/GuestUi` and `Libs/AdminUi`. `Libs/Box` stays Qt-free.
- C++26 with GCC 16. No C++26 contracts. Reflection stays confined to `Libs/Settings/Source/Json.cpp`.
- One thread owns core state. Core code never locks.
  - Settings files, the event folder and USB sticks are read and written only on the controller's settings thread.
  - Nothing that blocks runs on the GUI thread.
- All async work is owned by an async scope and is stopped and drained on shutdown. No detached threads. A call that hands work to another thread spawns that hop into the scope.
- Guests never see a technical error. A session in progress is never cut short by the admin. Counted copies always print.
- Every piece of data has one owner. No `std::shared_ptr` for data ownership in public interfaces. An internal one needs a comment saying why.
- No nested conditional operators.
- `main.cpp` does not know any device library by name, apart from the camera backends it already lists. CUPS, WebDAV, ESPHome and the download server stay behind `Libs/Box`.
- The admin uses standard Qt Quick Controls with no custom styling. Its texts are German source strings in `qsTr()`. Text that comes from files, devices or the network is shown with `textFormat: Text.PlainText`.
- There is no on-screen keyboard. Names and addresses are typed on a USB keyboard. Only PINs have a pad.
- While the admin menu is unlocked, no new session starts (`Photobox::holdStarts`).
- Credentials are never logged and never shown in a status row:
  - the WebDAV password, which the storage page shows only as dots in a password field;
  - the Wi-Fi password;
  - the admin PIN.
- Comments explain intent, are real and easy sentences, are short, and never join sentences with `;`. Doc comments use Doxygen syntax.
- Commit messages follow Conventional Commits and carry no Claude co-author or attribution line.
- Tests live in `Tests/` next to their library and are named `<Name>.test.cpp` for C++ and `tst_<Name>.qml` for QML. They run through CTest and `nix flake check`. No test depends on a path that exists only on one machine, a running CUPS, a USB stick or a camera.
- **Qt skills:** every step that writes Qt or QML loads the matching skill first:
  - `qt-qml` for QML;
  - `qt-qml-test` for QML tests;
  - `qt-cpp-review` for bridge C++;
  - `qt-cmake-project` for Qt CMake.
  Before each QML commit, run `qt-qml-review` and the module's `_qmllint` target, and the target reports no warnings.
- Builds on this machine run with at most 3 parallel jobs (`-j 3`, `--option cores 6 --max-jobs 1`). Linking ran out of memory at higher counts.

### Rules decided for this plan

- **Apply:**
  - "Übernehmen" applies the box draft first, when it differs from the saved box, then the event draft.
  - A box apply that comes back with problems stops there, so the event is not applied on top of a box that was refused.
  - "Verwerfen" resets both drafts and puts the camera back to the saved values.
- **The file picker:**
  - The roots are the event folder and every mount point under `/media`, `/run/media` and `/mnt`, read from `/proc/self/mounts`.
  - It lists folders and files with the asked extensions, case-insensitive.
  - A chosen file is copied, never moved:
    - collage templates go to `<event>/templates/`;
    - CA files go to `<data>/certificates/`.
  - A name that already exists gets `-2`, `-3`, … before the extension, so an existing file is never overwritten.
  - The copy goes to a temporary file first and is renamed when complete, so a stick pulled mid-copy leaves nothing behind.
- **Printer:**
  - The page lists the CUPS destinations (`cupsGetDests2`) and, for the chosen one, its paper sizes (`cupsGetDestMediaCount` and `cupsGetDestMediaByIndex`, with and without `CUPS_MEDIA_FLAGS_BORDERLESS`).
  - Choosing a paper size replaces `PrinterSettings::options` with what `cupsAddDestMediaOptions()` makes for it. The implementer checks it against `<cups/cups.h>` 2.4. If it is missing, `media` alone is written.
  - Borderless sizes are labelled "randlos".
  - A destination typed by hand (an IPP address) stays possible.
- **ESPHome:**
  - Each device has an id, a kind (Buzzer or Kameralicht) and a URL.
  - An id cannot change once saved, because sessions name their buzzers by it. Renaming is remove plus add.
  - Which session a buzzer starts is set on the sessions page, through the session's triggers.
- **Storage targets:**
  - An id cannot change once saved, because the upload queue names the target by it.
  - Removing a target and applying drops its waiting uploads from the current event's queue. Other events keep theirs until the admin removes the target there too.
  - "Erneut senden" queues every photo of the current event for that target again. WebDAV PUT overwrites, so a photo the target already has is simply sent once more.
- **Camera:**
  - The page shows the curated settings the connected camera reports, with live view above them.
  - Changing a value applies it to the camera at once and writes it into the event draft. "Übernehmen" saves it.
  - "Scharfstellen" calls `focusNow()`.
  - Without a camera, the page says "Keine Kamera verbunden".
- **Collage:**
  - A session becomes a collage by picking a template.
  - The slots are offered in document order, all chosen at first. The admin can leave slots out and reorder the rest.
  - The preview renders the template with test patterns, at most 800 px on the longer side.
- **Wi-Fi and download:**
  - Wi-Fi has a switch, an SSID and a password.
  - The download address is typed, or picked from the box's IPv4 addresses, which builds `http://<ip>:<port>`. Loopback is left out.

## Review Focus

- **A USB stick pulled while the picker shows it, or during the copy.** Expected: the picker says the folder is gone, and the event folder holds no partial file. Test in Task 2: an import from a source that disappears mid-copy leaves no file and no temp file.
- **A template picked twice, or one named like a template another session uses.** Expected: the second copy gets a new name, and the other session's file is untouched. Test in Task 2: importing `a.svg` twice gives `a.svg` and `a-2.svg`.
- **CUPS not running, or a CUPS that never answers.** Expected: the printer page shows "Keine Drucker gefunden" within 5 s, and the admin never freezes. Test in Task 3: `CUPS_SERVER` pointing at a free local port gives an empty list, no throw.
- **The camera dropping while the camera page is open.** Expected: the page falls back to "Keine Kamera verbunden" and offers the settings again after the reconnect. Applying meanwhile fails with a problem, not a crash. Test in Task 6: a test camera whose `readSettings()` fails gives an empty list and a problem.
- **A box with no network but loopback.** Expected: the address list is empty and a typed address still works. Test in Task 1: `ipv4Addresses()` from a fake list with only `lo` returns nothing.

---

### Task 1: The box draft, Apply for both layers, and the Wi-Fi page

**Files:**
- Create:
  - `Libs/Net/Include/Pbox/Net/Interfaces.hpp`, `Libs/Net/Source/Interfaces.cpp`;
  - `Libs/QtBridge/Include/Pbox/Ui/AdminBoxModel.hpp`, `Libs/QtBridge/Source/AdminBoxModel.cpp`;
  - `Libs/AdminUi/WifiPage.qml`.
- Modify:
  - `Libs/QtBridge/Include/Pbox/Ui/AdminViewModel.hpp` and `Source/AdminViewModel.cpp`;
  - `Libs/AdminUi/AdminOverlay.qml` (one tab per page, Apply);
  - the CMake lists.
- Test:
  - `Libs/Net/Tests/Interfaces.test.cpp`;
  - `Libs/QtBridge/Tests/AdminBoxModel.test.cpp`;
  - `Libs/AdminUi/Tests/tst_WifiPage.qml`.

**Interfaces:**
- Produces:
  - `struct NetworkAddress { std::string interface; std::string ipv4; };`
  - `std::vector<NetworkAddress> ipv4Addresses();` reads `getifaddrs`. Its testable core is `std::vector<NetworkAddress> ipv4AddressesFrom(std::span<const NetworkAddress> all)`, which drops loopback (`127.0.0.0/8`) and sorts by interface name.
  - **`class AdminBoxModel : public QObject`**, created by and owned by `AdminViewModel` (no parent pointer handed to QML). It has these properties, each `NOTIFY draftChanged`:
    - `bool wifiEnabled`, `QString wifiSsid`, `QString wifiPassword`;
    - `bool downloadEnabled`, `QString downloadAddress`, `int downloadPort`;
    - `QVariantList addresses`, each `{interface, ipv4}`, notifying `addressesChanged`.
  - `AdminBoxModel` has these invokables:
    - `Q_INVOKABLE void refreshAddresses()`;
    - `Q_INVOKABLE void useAddress(const QString &ipv4)`, which sets `http://<ipv4>:<downloadPort>`.
  - `BoxSettings draft() const`, `void reset(const BoxSettings &saved)` and `bool changed(const BoxSettings &saved) const`, which ignores `admin_pin`.
  - `AdminViewModel`:
    - gains `Q_PROPERTY(Pbox::Ui::AdminBoxModel *box READ box CONSTANT FINAL)`;
    - renames `applyEvent()` to `Q_INVOKABLE void apply()`;
    - gets a new `Change::BoxThenEvent`.
  - `apply()` runs `applyBox(draft)`. Then, only when that returns no problems and the event differs, it runs `applyEvent(event)`, as one `run()`.
  - `setPin` still applies the saved box with the new PIN only, and writes the PIN into the box draft too.

- [ ] **Step 1: Write the failing tests.**
  - `Interfaces.test.cpp`:
    - `"loopback is left out"`: `{lo,127.0.0.1}`, `{eth0,192.168.4.1}` gives only `eth0`;
    - `"a box with only loopback offers nothing"`.
  - `AdminBoxModel.test.cpp`, on the `AdminRig` from `AdminViewModel.test.cpp` (move the rig into `Libs/QtBridge/Tests/AdminRig.hpp` first):
    - `"Wi-Fi edits apply with the next Apply"`: set SSID "Photobox" and password "geheim12", call `apply()` and settle. The snapshot's `box.wifi` holds them, and `fakes.built.size() == 2`, because the devices were rebuilt.
    - `"a box change that is refused leaves the event unsaved"`: set the port to 80 and an invalid download address "ftp://x", change the countdown to 5, and apply. The problem for `phone_download.address` shows, and `snapshot().event.countdown == 3s`.
    - `"a new PIN keeps unsaved Wi-Fi edits"`.
    - `"discard resets the box draft"`.
    - `"the PIN alone is no box change"`: `changed()` is false after `setPin`.
  - `tst_WifiPage.qml`, with a stub `box`:
    - the switch shows and hides the fields;
    - picking an address writes `http://192.168.4.1:8080` through `useAddress`.
- [ ] **Step 2: Run them to verify they fail.** Run `cmake --build --preset developer -j 3 --target NetTests QtBridgeTests AdminUiQmlTests`. Expected: a compile failure on the missing types.
- [ ] **Step 3: Implement.**
  - The overlay's tabs become Event, Sessions, WLAN, Drucker, ESPHome, Speicher, Kamera and Status. Later tasks fill in their pages, and the empty ones say "Kommt bald" until then.
  - The Wi-Fi password field uses `echoMode: TextInput.Normal`, because guests see it in the join code anyway.
  - The box pages are disabled while `admin.busy`, like the event pages.
- [ ] **Step 4: Run the tests and the suite.** Run `ctest --preset developer -j 6`. Expected: all pass.
- [ ] **Step 5: Commit** `feat(ui): edit the box layer and its Wi-Fi from the admin`.

---

### Task 2: The file picker

**Files:**
- Create:
  - `Libs/Box/Include/Pbox/Box/FileBrowser.hpp`, `Libs/Box/Source/FileBrowser.cpp`;
  - `Libs/QtBridge/Include/Pbox/Ui/FilePickerModel.hpp`, `Source/FilePickerModel.cpp`;
  - `Libs/AdminUi/FilePicker.qml`.
- Modify: `Libs/Box/Include/Pbox/Box/BoxController.hpp` and `Source/BoxController.cpp`.
- Test:
  - `Libs/Box/Tests/FileBrowser.test.cpp`;
  - `Libs/QtBridge/Tests/FilePickerModel.test.cpp`;
  - `Libs/AdminUi/Tests/tst_FilePicker.qml`.

**Interfaces:**
- Produces, Qt-free and blocking:
  - `struct BrowseRoot { std::string label; std::filesystem::path path; };`
  - `std::vector<BrowseRoot> browseRoots(const std::filesystem::path &event_folder, const std::filesystem::path &mounts = "/proc/self/mounts");`. The event folder comes first and is labelled "Event". Each stick is labelled by its last path part. The mount paths in `/proc/self/mounts` are octal-escaped (`\040` for a space).
  - `struct BrowseEntry { std::string name; bool folder; };`
  - `std::expected<std::vector<BrowseEntry>, std::string> listFolder(const std::filesystem::path &folder, std::span<const std::string> extensions);`. It lists folders first, then files, each by name. Hidden entries are left out.
  - `std::expected<std::filesystem::path, std::string> importFile(const std::filesystem::path &source, const std::filesystem::path &into);`. It returns the new file's name, and follows the rules above.
- Produces on `BoxController`. Each runs on the settings thread and is nested in the controller's scope:
  - `RootsSender browseRoots()`;
  - `ListSender listFolder(std::filesystem::path folder, std::vector<std::string> extensions)`;
  - `ImportSender importFile(std::filesystem::path source, ImportPlace place)`, where `enum class ImportPlace { Templates, Certificates }`. It completes with the path relative to the event folder (for templates) or to the data folder (for certificates).
- Produces in the bridge:
  - `class FilePickerModel : public QObject`, with `QVariantList roots`, `QString folder`, `QVariantList entries` and `QString problem`;
  - `Q_INVOKABLE void open(const QStringList &extensions, int place)`, `enter(name)`, `up()` and `choose(name)`. The place is an `ImportPlace` and is kept until the choice.
  - `signal imported(QString relative_path, int place)`, with `signal failed(QString message)` instead when the import fails. Whoever opened the picker remembers which row asked, and acts only on its own place.
  - `AdminViewModel` owns one and exposes it as `filePicker`.
- `FilePicker.qml` is a modal `Popup` showing the roots, the folder path, a list and "Zurück". A tap on a folder enters it, and a tap on a file chooses it.

- [ ] **Step 1: Write the failing tests** (`FileBrowser.test.cpp`, with a `TempDir`):
  - `"the event comes first and sticks follow"`: a fake mounts file with `/dev/sda1 /media/USB\040STICK vfat …` and `/dev/root / ext4 …` gives `[Event, "USB STICK"]`.
  - `"folders come first and only the asked files show"`: `.SVG` matches `svg`, and `.hidden` is left out.
  - `"a second import gets a new name"`: importing `a.svg` twice gives `a.svg` and `a-2.svg`, and both files exist with the source's bytes.
  - `"a source that vanishes leaves nothing behind"`: import from a path that does not exist. The result is an error, and the target folder is empty (no `.tmp`).
  - `"a stick that is gone is a problem, not a throw"`: `listFolder` on a missing folder returns an error.
  - `FilePickerModel.test.cpp`: `open({"svg"}, Templates)` lists the roots. `choose("a.svg")` emits `imported("templates/a.svg", Templates)`.
  - `tst_FilePicker.qml`: with a stub model, a tap on a folder calls `enter`, and on a file calls `choose`.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.**
  - The import copies to `<into>/.<name>.tmp`, then renames the copy into place.
  - `FilePickerModel` keeps the absolute folder in C++ and never takes a path from QML. QML only passes entry names, so it cannot reach outside a root.
- [ ] **Step 4: Run the tests.** Expected: all pass.
- [ ] **Step 5: Commit** `feat(box): pick files from the event folder and USB sticks`.

---

### Task 3: The printer page with CUPS queues and paper

**Files:**
- Create:
  - `Libs/Devices/Cups/Include/Pbox/Devices/Cups/Queues.hpp`, `Libs/Devices/Cups/Source/Queues.cpp`;
  - `Libs/Box/Include/Pbox/Box/PrinterQueue.hpp`;
  - `Libs/AdminUi/PrinterPage.qml`.
- Modify:
  - `Libs/Box/Source/BoxController.cpp` and its header;
  - `AdminBoxModel`.
- Test:
  - `Libs/Devices/Cups/Tests/Queues.test.cpp`;
  - `Libs/QtBridge/Tests/AdminBoxModel.test.cpp`;
  - `Libs/AdminUi/Tests/tst_PrinterPage.qml`.

**Interfaces:**
- Produces in `Libs/Box` (Qt-free and CUPS-free, so the bridge never sees CUPS):
  - `struct PaperSize { std::string media; std::string label; bool borderless; std::map<std::string, std::string> options; };`
  - `struct PrinterQueue { std::string name; std::string description; bool is_default; };`
- Produces in the Cups library:
  - `std::vector<PrinterQueue> listCupsQueues(std::chrono::seconds timeout);`
  - `std::vector<PaperSize> listPaperSizes(const std::string &queue, std::chrono::seconds timeout);`
  - `PaperSize paperSizeFrom(const cups_size_t &size, bool borderless);`, which is pure. The label is "100 × 150 mm" from the size's hundredths of a millimetre, plus ", randlos" when borderless.
- Produces on `BoxController`, both run on the settings thread with a 5 s timeout:
  - `QueuesSender printerQueues()`;
  - `PaperSender paperSizes(std::string queue)`.
- Produces on `AdminBoxModel`:
  - `QString printerDestination`, `QVariantList printerQueues`, `QVariantList paperSizes` and `QString paperSize`, which is the chosen `media`;
  - `bool printerEnabled`;
  - `Q_INVOKABLE void refreshPrinters()` and `Q_INVOKABLE void choosePaper(const QString &media)`.
- Folded notes:
  - A named-queue test runs with `CUPS_SERVER` at a free port and expects the printer's status row to say it is not set up in CUPS.

- [ ] **Step 1: Write the failing tests.**
  - `Queues.test.cpp`:
    - `"a size is labelled in millimetres"`: a size of 10160×15240 hundredths of a millimetre gives "102 × 152 mm".
    - `"a borderless size says so"`.
    - `"no CUPS gives no queues"`: set `CUPS_SERVER=127.0.0.1:<free port>` and call `listCupsQueues(5s)`. The result is empty, it does not throw, and it returns within the 5 s.
    - `"a queue CUPS does not know is reported"`: a `CupsPrinter` for "nope" under the same `CUPS_SERVER` reports `DeviceHealth::Error`.
  - `AdminBoxModel.test.cpp`, with fake printer listing injected through `BoxControllerOptions`. Add `std::function<std::vector<PrinterQueue>()> list_printers` and `std::function<std::vector<PaperSize>(const std::string &)> list_paper` there, both defaulting to the CUPS ones:
    - `"choosing a paper writes its options"`;
    - `"refreshing keeps a typed destination"`.
  - `tst_PrinterPage.qml`: picking a queue calls the model, and a borderless entry shows "randlos".
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** RAII for `cups_dest_t` lists and `cups_dinfo_t` comes from the library's existing `Handles.hpp`.
- [ ] **Step 4: Run the tests.** Hand check with `ippeveprinter -f … Test`: the queue and its sizes are listed.
- [ ] **Step 5: Commit** `feat(ui): choose the printer and its paper from the CUPS queues`.

---

### Task 4: The ESPHome page and the sessions' buzzers

**Files:**
- Create:
  - `Libs/QtBridge/Include/Pbox/Ui/EspHomeModel.hpp`, `Source/EspHomeModel.cpp`;
  - `Libs/AdminUi/EspHomePage.qml`.
- Modify:
  - `AdminBoxModel`;
  - `Libs/QtBridge/Source/AdminSessionModel.cpp` (the triggers in `setData`);
  - `Libs/AdminUi/SessionsPage.qml`;
  - `Libs/Core/Source/Lights.cpp`, `Libs/Core/Include/Pbox/Core/Lights.hpp`;
  - `Libs/Settings/Source/Validation.cpp`.
- Test:
  - `Libs/QtBridge/Tests/EspHomeModel.test.cpp`;
  - `Libs/AdminUi/Tests/tst_EspHomePage.qml`;
  - `tst_SessionsPage.qml`.

**Interfaces:**
- Produces:
  - **`EspHomeModel : QAbstractListModel`**:
    - roles `deviceId`, `kind` (0 Buzzer, 1 Kameralicht), `url` and `saved` (true for ids in the saved box);
    - `Q_INVOKABLE void add(int kind)`, which gives the id `buzzer-<n>` or `licht`;
    - `Q_INVOKABLE void remove(int row)`;
    - `setData` refuses an id change on a saved row and an empty URL.
  - `AdminBoxModel` exposes it as `esphome`, and `AdminBoxModel::buzzerIds` as a `QStringList`.
  - `AdminSessionModel::setData(TriggersRole)` takes a `QStringList`.
- Folded notes:
  - `Lights.hpp` documents a null camera light and `apply()`.
  - `cameraLight` in `Lights.cpp` lists every case instead of `default:`.
  - The same trigger twice in one session now reads "'x' is listed twice", not "already starts another session".

- [ ] **Step 1: Write the failing tests.**
  - `"a saved id cannot change"`;
  - `"a new buzzer gets the next free id"`;
  - `"removing a buzzer drops it from every session's triggers on apply"`. This is a controller problem today: an unknown trigger is a validation error. So the view model drops dangling triggers from the session draft when a buzzer goes.
  - Validation: `"a trigger listed twice says so"`.
  - `tst_EspHomePage.qml`:
    - rows show their health dot from `admin.status` by name;
    - "Hinzufügen" calls `add`.
  - `tst_SessionsPage.qml`: `"a session's buzzers are picked from the box's"`. A CheckBox per buzzer id writes the triggers.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests.** Hand check with a flashed buzzer: add it, apply, press it, and the session starts.
- [ ] **Step 5: Commit** `feat(ui): set up the ESPHome buzzers and pick each session's buzzers`.

---

### Task 5: The storage page, with certificates, purge and resend

**Files:**
- Create:
  - `Libs/QtBridge/Include/Pbox/Ui/StorageTargetModel.hpp`, `Source/StorageTargetModel.cpp`;
  - `Libs/AdminUi/StoragePage.qml`.
- Modify:
  - `Libs/Settings/Include/Pbox/Settings/Settings.hpp` and `Source/Validation.cpp`;
  - `Libs/Storage/Include/Pbox/Storage/EventStorage.hpp`, `Source/EventStorage.cpp` and `Source/UploadQueue.cpp`;
  - `Libs/Core/Include/Pbox/Core/PhotoStorage.hpp`;
  - `Libs/Box/Source/StorageTargets.cpp` and `BoxController.cpp`;
  - `Libs/Net/Source/Url.cpp`.
- Test:
  - `Libs/Storage/Tests/EventStorage.test.cpp` and `UploadQueue.test.cpp`;
  - `Libs/Settings/Tests/Validation.test.cpp`;
  - `Libs/Net/Tests/Url.test.cpp`;
  - `Libs/QtBridge/Tests/StorageTargetModel.test.cpp`;
  - `Libs/AdminUi/Tests/tst_StoragePage.qml`.

**Interfaces:**
- Produces:
  - `WebDavSettings::ca_file` as `std::optional<std::filesystem::path>`, relative to the data folder. `makeStorageTargets` passes it on as `WebDavOptions::ca_file` (absolute).
  - `EventStorageOptions::forget_targets` as a `std::vector<std::string>`. Lines for these ids are dropped when the queue opens.
  - `virtual void PhotoStorage::resend(std::string target_id)`, pure. `EventStorage` queues every photo file of the event folder for that target on its storage thread, skipping ones already queued.
  - `BoxController::resend(std::string target_id)`.
  - The controller computes `forget_targets` as the saved targets that a box apply removed.
- Produces in the bridge:
  - **`StorageTargetModel : QAbstractListModel`**:
    - roles `targetId`, `url`, `user`, `password`, `caFile`, `saved` and `waiting`, the backlog from `admin.status`;
    - `add()`, `remove(row)` and `resend(row)`.
  - A CA file is picked through `FilePickerModel` with place `Certificates` and extensions `pem` and `crt`.
- Folded notes:
  - **URL handling moves to Boost.URL** (user ruling: no hand-written code for what Boost has). Link `Boost::url`.
    - `parseHttpUrl` keeps its signature and `HttpAddress` result, but is built on `boost::urls::parse_uri`. It accepts the schemes http and https, takes host, port and path from the parsed URL, and refuses user info, a query and a fragment.
    - `encodeSegment` uses `boost::urls::encode` with the path-segment character set.
    - A host with whitespace or `\` is refused by Boost.URL's grammar. `requireHttpUrl` and `requirePlainHttpUrl` in validation call `parseHttpUrl`, so the two share one rule set.
    - The existing `Url.test.cpp` cases stay as the safety net, and every one must still pass.
  - The upload queue catches a read error halfway through `uploads.txt` (`in.bad()`), keeps the lines read so far, and logs it.
  - A skipped save is logged.
  - The no-overwrite guard gets a test.

- [ ] **Step 1: Write the failing tests.**
  - `"a removed target's uploads are forgotten"`: queue two photos for "cloud", then open with `forget_targets = {"cloud"}`. The backlog is empty, and the file has no "cloud" lines.
  - `"a target left in box.json keeps its uploads"`: the plan 6 rule still holds.
  - `"resend queues every photo once more"`: three kept photos and one already queued give a backlog of 3.
  - `"a CA file reaches the target"`: build from settings with `ca_file = "certificates/nas.pem"`. The options hold `<data>/certificates/nas.pem`.
  - `"a host with a space or a backslash is refused"`, in both Url and Validation.
  - `"a queue file cut by a read error keeps what it read"`.
  - `"the password never shows in a status row"`.
  - `StorageTargetModel`: `"a saved id cannot change"`, and `"resend asks the controller for that target"`.
  - `tst_StoragePage.qml`:
    - the password field uses `TextInput.Password`;
    - "Erneut senden" is disabled for a target that is not saved yet.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** Removing a target asks once ("Wartende Fotos für dieses Ziel werden verworfen"), with Dialog's Ok and Cancel.
- [ ] **Step 4: Run the tests.** Hand check with `rclone serve webdav`: add a target, apply, take a photo, and it arrives. Remove the target, and its waiting uploads go.
- [ ] **Step 5: Commit** `feat(ui): set up storage targets with certificates, purge and resend`.

---

### Task 6: The camera page

**Files:**
- Create:
  - `Libs/QtBridge/Include/Pbox/Ui/CameraPageModel.hpp`, `Source/CameraPageModel.cpp`;
  - `Libs/AdminUi/CameraPage.qml`.
- Modify:
  - `BoxController` (`CameraSettings *cameraSettings()`);
  - `AdminViewModel` (`setCameraValue`, and the camera's reset on discard);
  - `Libs/AdminUi/AdminOverlay.qml` (`property var liveView`);
  - `Libs/GuestUi/GuestWindow.qml`, which passes `Backend.liveView`.
- Test:
  - `Libs/QtBridge/Tests/CameraPageModel.test.cpp`;
  - `Libs/AdminUi/Tests/tst_CameraPage.qml`.

**Interfaces:**
- Consumes: `CameraSettings` (`readSettings`, `applySetting`, `focusNow`, `setDesiredSettings`), and the plan 9 `TestCamera` extended with a settings fake.
- Produces:
  - `CameraPageModel : QObject`:
    - `QVariantList settings`, each `{id, label, kind, value, choices, readOnly}`;
    - `bool connected` and `QString problem`;
    - `Q_INVOKABLE void refresh()`, `apply(const QString &id, const QString &value)` and `focusNow()`.
  - `apply` runs `applySetting` and, when it succeeds, `AdminViewModel::setCameraValue(id, value)`, which writes `draft_.camera[id]`.
  - `discard()` gives the camera the saved values again through `setDesiredSettings`, then `applySetting` for each value that differs.
  - `CameraPage.qml` shows a `VideoOutput`.
    - While the page is visible, a `Binding { target: page.liveView; property: "videoSink"; value: video.videoSink; when: page.visible }` takes the live view over.
    - Its restore gives it back to the guest screen when the page hides.
    - Each setting shows by kind: Choice is a ComboBox, Toggle a Switch, Range a Slider over its choices, Text a TextField, and Action a Button.

- [ ] **Step 1: Write the failing tests.**
  - `"the page lists what the camera reports"`;
  - `"a changed value reaches the camera and the event"`;
  - `"discard puts the camera back"`;
  - `"a camera that fails to answer gives an empty page and a problem"`;
  - `"without camera settings the page says so"`, for a controller whose `cameraSettings()` is null.
  - `tst_CameraPage.qml`: a Choice row calls `apply` with the picked choice, and "Scharfstellen" calls `focusNow`.
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** The senders run on the camera's own thread. The model nests them in its scope and posts results back with `GuiDispatcher`, like `AdminViewModel::run`.
- [ ] **Step 4: Run the tests.** Hand check with the fake camera and then a real one: the live view shows, the ISO changes and is kept after Apply and a reconnect.
- [ ] **Step 5: Commit** `feat(ui): set the camera with live view from the admin`.

---

### Task 7: Collage templates with a preview

**Files:**
- Create:
  - `Libs/QtBridge/Include/Pbox/Ui/CollagePreviewProvider.hpp`, `Source/CollagePreviewProvider.cpp`;
  - `Libs/AdminUi/CollageEditor.qml`.
- Modify:
  - `BoxController` (`templateSlots`, `previewCollage`);
  - `Libs/Collage/Source/CollageTemplate.cpp`, for images with an id but no size;
  - `AdminSessionModel`, with roles `slots` (QStringList), `captureMode` (0 automatic, 1 manual) and a writable `templateFile`;
  - `Libs/AdminUi/SessionsPage.qml`;
  - `Apps/Photobox/main.cpp`, which registers the provider;
  - `Libs/GuestUi/Tests/main.cpp`.
- Test:
  - `Libs/Collage/Tests/CollageTemplate.test.cpp`;
  - `Libs/Box/Tests/BoxController.test.cpp`;
  - `Libs/QtBridge/Tests/AdminViewModel.test.cpp`;
  - `Libs/AdminUi/Tests/tst_CollageEditor.qml`.

**Interfaces:**
- Produces on `BoxController`, both on the settings thread:
  - `SlotsSender templateSlots(std::filesystem::path relative)`, which completes with `std::expected<std::vector<std::string>, std::string>`;
  - `PreviewSender previewCollage(CollageSettings collage)`, which completes with `std::expected<EncodedImage, std::string>`. It fills each slot with `makeTestPattern(slot size, index + 1)` through `encodeJpeg` and `prepareSlotPhoto`, renders, and scales to at most 800 px.
- Produces in the bridge:
  - `CollagePreviewProvider`, image provider id `collage-preview`. It keeps only the newest preview. The page asks for `image://collage-preview/<n>`, with a counter so a new preview reloads.
  - `AdminViewModel`:
    - `Q_INVOKABLE void pickTemplate(int row)` opens the file picker for `svg` with place `Templates`;
    - on `imported`, it sets the row's template, loads the slots and chooses all of them;
    - `Q_INVOKABLE void previewSession(int row)`.
  - A session with a template is a collage. "Kein Collage" clears the template and the slots.
- Folded note: an `<image>` with an id but no size is not a slot and no longer fails the template.

- [ ] **Step 1: Write the failing tests.**
  - `"an image without a size is not a slot"`;
  - `"the slots come in document order"`;
  - `"the preview fills every chosen slot"`: decode the JPEG, its longer side is at most 800, and its pixels differ from the empty template;
  - `"a broken template is a problem, not a throw"`;
  - `"picking a template makes the session a collage with all its slots"`;
  - `"a slot can be left out and the order changed"`, through the slots role.
  - `tst_CollageEditor.qml`:
    - slot rows have up, down and an on/off CheckBox;
    - the capture mode switch writes `captureMode`;
    - the preview Image's source changes after "Vorschau".
- [ ] **Step 2: Run them to verify they fail.**
- [ ] **Step 3: Implement.** The editor opens below a session row when the session is a collage, or from "Collage-Vorlage wählen".
- [ ] **Step 4: Run the tests.** Hand check: put an Inkscape template on a USB stick, pick it, reorder two slots, preview, apply, run a session, and the photos land in the chosen order.
- [ ] **Step 5: Commit** `feat(ui): pick collage templates with slots and a preview`.

---

## Hand test (with the user)

1. Set the Wi-Fi and pick the download address from the list. Scan both codes on a phone.
2. Pick a CUPS queue and a borderless paper size, then print a photo.
3. Add a buzzer, give it to a session, press it.
4. Add a WebDAV target with a CA file from a USB stick. Take a photo, check it arrives, then use "Erneut senden".
5. Change the ISO with live view, apply, unplug and replug the camera, and the ISO is kept.
6. Pick a collage template from a USB stick, preview it, and run the collage.
