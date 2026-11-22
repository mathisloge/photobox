// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Qt.labs.StyleKit
import Photobox.Admin

TestCase {
    id: testCase
    StyleKit.style: PhotoboxStyle {}
    name: "AdminOverlay"
    when: windowShown
    visible: true
    width: 1280
    height: 720

    StubAdmin {
        id: stubAdmin
    }

    Component {
        id: overlayComponent
        AdminOverlay {
            admin: stubAdmin
        }
    }

    // A control on a page without a section, which the test puts on the status page.
    Component {
        id: probeButton
        Button {
            property int presses: 0
            text: "Probe"
            onClicked: presses += 1
        }
    }

    // Hidden pages hold buttons of the same name, so only a shown one counts.
    function findButton(item, label) {
        if (!item.visible)
            return null;
        if (item.text === label && item.clicked !== undefined)
            return item;
        for (let i = 0; i < item.children.length; ++i) {
            const found = findButton(item.children[i], label);
            if (found)
                return found;
        }
        return null;
    }

    function init() {
        stubAdmin.busy = false;
        stubAdmin.boxBroken = false;
        stubAdmin.eventBroken = false;
        stubAdmin.repairNeeded = false;
        stubAdmin.replaceBroken = false;
        stubAdmin.appliedWith = undefined;
        stubAdmin.unlocked = true;
        stubAdmin.pinSet = true;
        stubAdmin.waitingForGuests = false;
        stubAdmin.problems = [];
        stubAdmin.eventName = "Hochzeit";
        stubAdmin.status.errorKinds = [];
        stubAdmin.touches = 0;
        stubAdmin.applies = 0;
        stubAdmin.statusReads = 0;
        stubAdmin.newPin = "";
        stubAdmin.box.storage.clear();
        stubAdmin.box.printerSection.changed = false;
        stubAdmin.box.printerSection.problems = [];
        stubAdmin.event.detailsSection.changed = false;
        stubAdmin.event.timingSection.changed = false;
        stubAdmin.event.lookSection.changed = false;
        stubAdmin.sessions.listSection.changed = false;
        stubAdmin.sessions.sessionSection.changed = false;
        stubAdmin.sessions.sessionSection.sessionId = "";
        stubAdmin.sessions.clear();
        stubAdmin.leaveAnswers = [];
        stubAdmin.events = [];
        stubAdmin.currentEvent = "";
        stubAdmin.switchedTo = "";
        stubAdmin.camera.settings = [];
        stubAdmin.box.esphome.clear();
        stubAdmin.box.buzzerIds = [];
        stubAdmin.box.printerEnabled = false;
        stubAdmin.box.wifiEnabled = false;
        stubAdmin.box.downloadEnabled = false;
        stubAdmin.status.clear();
        stubAdmin.guestWarnings = [];
    }

    // The pages in the order the rail lists them.
    readonly property var railOrder: ["statusPage", "cameraPage", "printerPage", "storagePage", "espHomePage", "eventPage", "sessionsPage", "timingPage", "lookPage", "wifiPage", "boxPage"]

    function openOverlay() {
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        return overlay;
    }

    // Collects what a test looks for in the order the items lie on the screen.
    function collect(item, wanted) {
        const found = [];
        const visit = child => {
            if (wanted(child))
                found.push(child);
            for (let i = 0; i < child.children.length; ++i)
                visit(child.children[i]);
        };
        visit(item);
        return found;
    }

    function problemTexts(item) {
        return collect(item, child => child.objectName === "problem").map(label => label.text);
    }

    function railEntry(overlay, page) {
        const entry = findChild(overlay.contentItem, "rail-" + page);
        verify(!!entry, "rail entry for " + page);
        return entry;
    }

    // Goes to a page the way the admin does, through its rail entry.
    function showPage(overlay, name) {
        mouseClick(railEntry(overlay, name));
        const page = findChild(overlay.contentItem, name);
        tryCompare(page, "visible", true);
        // A hidden page is laid out once it shows, and a press before that would miss its controls.
        const content = findChild(page, "pageContent");
        tryVerify(() => content.width > 0 && content.mapToItem(page, 0, 0).y > 0);
        return page;
    }

    function topBarChild(overlay, name) {
        const child = findChild(findChild(overlay.contentItem, "topBar"), name);
        verify(!!child, "top bar has " + name);
        return child;
    }

    function typePin(pad, pin) {
        for (const digit of pin)
            mouseClick(findChild(pad, "key" + digit));
        mouseClick(findChild(pad, "keyOk"));
    }

    // The idle lock must not fire while the admin taps buttons, so a press on a control counts as a touch.
    // Status has no section and no save bar, so nothing but the menu's watcher counts the press.
    function test_a_press_on_a_button_counts_as_a_touch() {
        const overlay = openOverlay();
        const status = findChild(overlay.contentItem, "statusPage");
        compare(status.section, null);
        const button = createTemporaryObject(probeButton, findChild(status, "pageContent"));
        verify(!!button, "probe button");
        tryVerify(() => button.width > 0 && button.mapToItem(null, 0, 0).y > 0);
        const touches = stubAdmin.touches;
        mouseClick(button);
        compare(button.presses, 1);
        verify(stubAdmin.touches > touches);
    }

    function test_without_a_pin_the_menu_opens_at_once() {
        stubAdmin.unlocked = false;
        stubAdmin.pinSet = false;
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        verify(stubAdmin.unlocked);
    }

    // A box without a keyboard sets its PIN on the same pad as it unlocks with.
    function test_a_new_pin_is_typed_on_the_pad() {
        stubAdmin.pinSet = false;
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        mouseClick(findChild(overlay.contentItem, "setPin"));
        const pad = findChild(overlay, "newPin");
        tryCompare(findChild(overlay, "newPinPopup"), "opened", true);
        typePin(pad, "135");
        typePin(pad, "1357");
        compare(stubAdmin.newPin, "");
        compare(findChild(overlay, "newPinTitle").text, "PIN wiederholen");
        typePin(pad, "1357");
        compare(stubAdmin.newPin, "1357");
    }

    function test_a_mistyped_repeat_sets_no_pin() {
        stubAdmin.pinSet = false;
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        mouseClick(findChild(overlay.contentItem, "setPin"));
        const pad = findChild(overlay, "newPin");
        tryCompare(findChild(overlay, "newPinPopup"), "opened", true);
        typePin(pad, "1357");
        typePin(pad, "1358");
        compare(stubAdmin.newPin, "");
        compare(findChild(overlay, "newPinError").text, "Die PINs stimmen nicht überein, bitte noch einmal");
        compare(findChild(overlay, "newPinTitle").text, "Neue PIN, 4 bis 8 Ziffern");
    }

    // Once the menu locks, the PIN pad must not stay over the guests, where anyone could set a PIN.
    function test_locking_closes_the_new_pin_pad_too() {
        stubAdmin.pinSet = false;
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        mouseClick(findChild(overlay.contentItem, "setPin"));
        const popup = findChild(overlay, "newPinPopup");
        tryCompare(popup, "opened", true);
        const touches = stubAdmin.touches;
        mouseClick(findChild(popup.contentItem, "key1"));
        verify(stubAdmin.touches > touches);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        tryCompare(popup, "visible", false);
    }

    // A refused Apply says why, on the page that claims the field, or in the top bar when no page does.
    function test_every_problem_is_listed_with_its_place() {
        stubAdmin.problems = [{ file: "events/a/event.json", line: 0, field: "camera.iso", message: "x" },
                              { file: "box.json", line: 3, field: "", message: "y" }];
        const overlay = openOverlay();
        const camera = showPage(overlay, "cameraPage");
        const onCamera = findChild(camera, "pageProblems");
        compare(onCamera.visible, true);
        compare(problemTexts(onCamera), ["events/a/event.json camera.iso: x"]);
        const unclaimed = topBarChild(overlay, "unclaimedProblems");
        compare(unclaimed.visible, true);
        compare(problemTexts(unclaimed), ["box.json:3: y"]);
        for (const name of railOrder.filter(name => name !== "cameraPage")) {
            const page = showPage(overlay, name);
            compare(findChild(page, "pageProblems").visible, false, name);
        }
    }

    // The files name rows by their place, and each row belongs to the page that shows its list.
    function test_row_problems_from_the_files_show_on_their_page() {
        const placed = [["storage[0].webdav.url", "storagePage"], ["esphome[1].id", "espHomePage"],
                        ["sessions[0].id", "sessionsPage"], ["sessions[0].collage.slots[2]", "sessionsPage"],
                        ["printer.options.x", "printerPage"], ["current_event", "eventPage"],
                        ["countdown", "timingPage"], ["theme.title_font", "lookPage"]];
        stubAdmin.problems = placed.map(([field]) => ({ file: "box.json", line: 0, field: field, message: "m" }));
        const overlay = openOverlay();
        for (const [field, name] of placed) {
            const list = findChild(showPage(overlay, name), "pageProblems");
            compare(list.visible, true, field);
            verify(problemTexts(list).includes("box.json %1: m".arg(field)), field);
        }
        compare(topBarChild(overlay, "unclaimedProblems").visible, false);
    }

    function test_the_next_person_finds_an_empty_pad() {
        stubAdmin.unlocked = false;
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        const pad = findChild(overlay.contentItem, "pinPad");
        mouseClick(findChild(pad, "key1"));
        compare(pad.typed, "1");
        overlay.close();
        tryCompare(overlay, "opened", false);
        compare(pad.typed, "");
    }

    function test_a_locked_pad_gives_the_screen_back() {
        stubAdmin.unlocked = false;
        const overlay = createTemporaryObject(overlayComponent, testCase, { lockedTimeout: 50 });
        overlay.open();
        tryCompare(overlay, "opened", true);
        tryCompare(overlay, "opened", false, 2000);
    }

    // Whatever is typed during a change would be lost when its end loads the saved values again.
    function test_a_running_change_holds_the_editing_pages() {
        stubAdmin.pinSet = false;
        stubAdmin.busy = true;
        const overlay = openOverlay();
        const contentOf = name => findChild(findChild(overlay.contentItem, name), "pageContent");
        const eventContent = contentOf("eventPage");
        verify(!!eventContent, "Object exists");
        compare(eventContent.enabled, false);
        compare(contentOf("sessionsPage").enabled, false);
        compare(topBarChild(overlay, "setPin").enabled, false);
        // The status stays usable during a save.
        compare(contentOf("statusPage").enabled, true);
        // The rail too, so the admin can look at another page meanwhile.
        compare(railEntry(overlay, "eventPage").enabled, true);
        stubAdmin.busy = false;
        compare(eventContent.enabled, true);
    }

    // Without a readable box.json the PIN is unknown, so the menu must not open by itself.
    function test_a_box_file_that_cannot_be_read_keeps_the_menu_shut() {
        stubAdmin.unlocked = false;
        stubAdmin.pinSet = false;
        stubAdmin.repairNeeded = true;
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        compare(stubAdmin.unlocked, false);
        compare(findChild(overlay.contentItem, "repairNeeded").visible, true);
        compare(findChild(overlay.contentItem, "pinPad").visible, false);
    }

    // Ablauf saves the event through its own save bar, and the host passes the tick.
    function test_a_broken_event_is_replaced_only_when_ticked() {
        stubAdmin.eventBroken = true;
        stubAdmin.event.timingSection.changed = true;
        const overlay = openOverlay();
        compare(topBarChild(overlay, "brokenBanner").visible, true);
        showPage(overlay, "timingPage");
        const apply = findButton(overlay.contentItem, qsTr("Übernehmen"));
        compare(apply.objectName, "applyChanges");
        mouseClick(apply);
        compare(stubAdmin.appliedWith, false);
        const tick = topBarChild(overlay, "replaceBroken");
        mouseClick(tick);
        compare(stubAdmin.replaceBroken, true);
        mouseClick(apply);
        compare(stubAdmin.appliedWith, true);
        // The view model clears the tick with the lock, and the box follows it.
        stubAdmin.replaceBroken = false;
        compare(tick.checked, false);
    }

    // The menu is a popup that fills the screen, so the question must open above it to be reachable.
    function test_the_question_about_a_target_can_be_answered_over_the_menu() {
        const targets = stubAdmin.box.storage;
        targets.append({ targetId: "cloud", url: "https://a/dav", user: "anna", password: "x", caFile: "", saved: true });
        const overlay = openOverlay();
        showPage(overlay, "storagePage");
        const list = findChild(overlay, "targetList");
        verify(!!list, "Object exists");
        tryVerify(() => list.itemAt(0) !== null);
        mouseClick(findChild(list.itemAt(0), "removeTarget"));
        const dialog = findChild(overlay, "confirmRemove");
        verify(!!dialog, "Object exists");
        tryCompare(dialog, "opened", true);
        // It lies outside the menu, so it brings the menu's font itself.
        compare(dialog.font.pixelSize, 20);
        // The buttons are laid out after the dialog opened, and a press before that misses them.
        const ok = dialog.standardButton(Dialog.Ok);
        tryVerify(() => ok.mapToItem(null, 0, 0).x >= dialog.x);
        mouseClick(ok);
        tryCompare(targets, "count", 0);
    }

    // Both lie on the window's overlay, where guests could answer them or browse the box's files.
    function test_locking_closes_the_dialogs_of_a_page_too() {
        const targets = stubAdmin.box.storage;
        targets.append({ targetId: "cloud", url: "https://a/dav", user: "anna", password: "x", caFile: "", saved: true });
        const overlay = openOverlay();
        showPage(overlay, "storagePage");
        const list = findChild(overlay, "targetList");
        tryVerify(() => list.itemAt(0) !== null);
        const question = findChild(overlay, "confirmRemove");
        mouseClick(findChild(list.itemAt(0), "removeTarget"));
        tryCompare(question, "opened", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        tryCompare(question, "visible", false);
        compare(targets.count, 1);

        stubAdmin.unlocked = true;
        overlay.open();
        tryCompare(overlay, "opened", true);
        showPage(overlay, "storagePage");
        const pick = findChild(list.itemAt(0), "pickCertificate");
        const dialog = findChild(pick, "fileDialog");
        mouseClick(pick);
        tryCompare(dialog, "visible", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        tryCompare(dialog, "visible", false);
    }

    // The question lies on the window's overlay, so the lock must take it away with the menu.
    function test_locking_closes_the_question_before_removing_a_session() {
        stubAdmin.sessions.append({ sessionId: "single", name: "Einzelfoto", color: "#c2185b", printMode: 1, maxCopies: 3,
                                    isCollage: false, templateFile: "", triggers: [], slots: [], availableSlots: [],
                                    captureMode: 0 });
        stubAdmin.sessions.append({ sessionId: "gif", name: "GIF", color: "#c2185b", printMode: 1, maxCopies: 3,
                                    isCollage: false, templateFile: "", triggers: [], slots: [], availableSlots: [],
                                    captureMode: 0 });
        const overlay = openOverlay();
        const page = showPage(overlay, "sessionsPage");
        const list = findChild(page, "sessionList");
        tryVerify(() => list.itemAtIndex(0) !== null && list.itemAtIndex(0).width > 0);
        const question = findChild(overlay, "removeSessionDialog");
        mouseClick(findChild(list.itemAtIndex(0), "removeSession"));
        tryCompare(question, "opened", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        tryCompare(question, "visible", false);
        compare(stubAdmin.sessions.count, 2);
    }

    function test_the_menu_opens_on_status() {
        const overlay = openOverlay();
        compare(overlay.currentPage, 0);
        compare(findChild(overlay.contentItem, "statusPage").visible, true);
        showPage(overlay, "printerPage");
        overlay.close();
        tryCompare(overlay, "opened", false);
        stubAdmin.unlocked = true;
        overlay.open();
        tryCompare(overlay, "opened", true);
        compare(overlay.currentPage, 0);
        tryCompare(findChild(overlay.contentItem, "statusPage"), "visible", true);
        compare(findChild(overlay.contentItem, "printerPage").visible, false);
    }

    // The menu has no padding of its own, so the bar and the rail use the whole screen.
    function test_the_top_bar_and_the_rail_reach_the_edges() {
        const overlay = openOverlay();
        const bar = findChild(overlay.contentItem, "topBar");
        const rail = findChild(overlay.contentItem, "rail");
        tryVerify(() => bar.width === testCase.width);
        compare(bar.mapToItem(null, 0, 0), Qt.point(0, 0));
        compare(rail.mapToItem(null, 0, 0).x, 0);
        compare(rail.width, 240);
        compare(topBarChild(overlay, "lockAndClose").parent.height, 72);
    }

    // The style would draw the bar on every page, also where nothing scrolls.
    function test_only_a_page_taller_than_the_screen_shows_a_scroll_bar() {
        const overlay = openOverlay();
        const barOf = page => findChild(page, "pageFlickable").ScrollBar.vertical;
        compare(barOf(showPage(overlay, "printerPage")).visible, false);
        const timing = showPage(overlay, "timingPage");
        tryCompare(barOf(timing), "visible", true);
    }

    function test_the_rail_groups_the_pages() {
        const overlay = openOverlay();
        const entries = collect(overlay.contentItem, child => child.objectName.startsWith("rail-"));
        compare(entries.map(entry => entry.objectName), railOrder.map(name => "rail-" + name));
        const groups = collect(overlay.contentItem, child => child.objectName === "railGroup" && child.visible);
        compare(groups.map(label => label.text), ["Am Abend", "Vorbereitung"]);
    }

    // 11 entries and two headers fit under the top bar, so the rail holds still without banners.
    function test_the_rail_fits_the_screen() {
        const overlay = openOverlay();
        const rail = findChild(overlay.contentItem, "rail");
        tryVerify(() => rail.height === testCase.height - 72);
        const last = railEntry(overlay, railOrder[railOrder.length - 1]);
        verify(last.mapToItem(null, 0, last.height).y <= testCase.height, "the last entry shows");
        compare(rail.interactive, false);
    }

    // The banners and the problems take room from the rail, which then scrolls to its last entry.
    function test_every_rail_entry_can_be_reached_with_both_banners() {
        stubAdmin.boxBroken = true;
        stubAdmin.pinSet = false;
        stubAdmin.problems = [{ file: "box.json", line: 0, field: "camera_recovery_timeout", message: "too short" }];
        const overlay = openOverlay();
        compare(topBarChild(overlay, "brokenBanner").visible, true);
        compare(topBarChild(overlay, "pinBanner").visible, true);
        compare(topBarChild(overlay, "unclaimedProblems").visible, true);
        const bar = findChild(overlay.contentItem, "topBar");
        const rail = findChild(overlay.contentItem, "rail");
        tryVerify(() => bar.height > 72 && rail.height > 0 && rail.height === testCase.height - bar.height);
        verify(rail.interactive, "the rail scrolls");
        const railTop = rail.mapToItem(null, 0, 0).y;
        const railBottom = railTop + rail.height;
        for (const name of railOrder) {
            const entry = railEntry(overlay, name);
            // Where a flick could bring it, so its bottom edge meets the rail's.
            const top = entry.mapToItem(rail.contentItem, 0, 0).y;
            rail.contentY = Math.max(0, Math.min(top + entry.height - rail.height, rail.contentHeight - rail.height));
            const shownTop = entry.mapToItem(null, 0, 0).y;
            verify(shownTop >= railTop - 0.5 && shownTop + entry.height <= railBottom + 0.5, name);
        }
        // A real flick to the end, then a tap.
        rail.contentY = 0;
        mouseDrag(rail, rail.width / 2, rail.height - 20, 0, -(rail.height - 40));
        tryCompare(rail, "moving", false);
        const box = railEntry(overlay, "boxPage");
        tryVerify(() => box.mapToItem(null, 0, box.height).y <= railBottom + 0.5);
        mouseClick(box);
        tryCompare(findChild(overlay.contentItem, "boxPage"), "visible", true);
    }

    // Every rail entry must show its own page and hide the others.
    function test_each_rail_entry_shows_its_page() {
        const overlay = openOverlay();
        for (const [index, name] of railOrder.entries()) {
            showPage(overlay, name);
            compare(overlay.currentPage, index);
            compare(railEntry(overlay, name).checked, true, name);
            for (const other of railOrder.filter(other => other !== name))
                compare(findChild(overlay.contentItem, other).visible, false, other);
        }
    }

    function test_a_device_in_error_puts_a_dot_on_its_page_and_on_status() {
        const overlay = openOverlay();
        const dotOf = name => findChild(railEntry(overlay, name), "alarmDot");
        stubAdmin.status.errorKinds = [1];
        compare(dotOf("printerPage").visible, true);
        compare(dotOf("statusPage").visible, true);
        compare(dotOf("cameraPage").visible, false);
        // The style gives the dot its alarm red.
        tryVerify(() => Qt.colorEqual(dotOf("printerPage").color, "#C62828"));
        stubAdmin.status.errorKinds = [];
        for (const name of railOrder)
            compare(dotOf(name).visible, false, name);
    }

    function test_a_problem_marks_the_page_that_claims_it() {
        stubAdmin.problems = [{ file: "box.json", line: 0, field: "printer.destination", message: "x" }];
        const overlay = openOverlay();
        for (const name of railOrder)
            compare(findChild(railEntry(overlay, name), "problemMark").visible, name === "printerPage", name);
        compare(topBarChild(overlay, "unclaimedProblems").visible, false);
    }

    function test_a_problem_no_page_claims_shows_in_the_top_bar() {
        stubAdmin.problems = [{ file: "box.json", line: 0, field: "camera_recovery_timeout", message: "too short" }];
        const overlay = openOverlay();
        const unclaimed = topBarChild(overlay, "unclaimedProblems");
        compare(unclaimed.visible, true);
        compare(problemTexts(unclaimed), ["box.json camera_recovery_timeout: too short"]);
        for (const name of railOrder)
            compare(findChild(railEntry(overlay, name), "problemMark").visible, false, name);
    }

    function test_the_top_bar_names_the_event_and_the_pause() {
        const overlay = openOverlay();
        compare(topBarChild(overlay, "eventName").text, "Hochzeit");
        compare(topBarChild(overlay, "pausedNote").visible, true);
        compare(topBarChild(overlay, "pausedNote").text, "Neue Sessions pausiert");
    }

    function test_the_top_bar_says_when_a_change_waits_for_the_guests() {
        const overlay = openOverlay();
        const note = topBarChild(overlay, "waitingNote");
        compare(note.visible, false);
        stubAdmin.waitingForGuests = true;
        compare(note.visible, true);
        compare(note.text, "Wartet, bis die Gäste fertig sind …");
    }

    function test_lock_and_close_closes_the_menu() {
        const overlay = openOverlay();
        mouseClick(topBarChild(overlay, "lockAndClose"));
        tryCompare(overlay, "opened", false);
        compare(stubAdmin.unlocked, false);
    }

    // A printer or the event folder may fail while the admin is on another page, and its dot must still come.
    function test_the_status_is_read_while_the_menu_is_open() {
        const overlay = openOverlay();
        showPage(overlay, "printerPage");
        const before = stubAdmin.statusReads;
        // Two reads two seconds apart, with room for a slow machine.
        tryVerify(() => stubAdmin.statusReads >= before + 2, 7000);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        compare(findChild(overlay, "statusTimer").running, false);
    }

    function test_locking_closes_the_menu() {
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
    }

    // The printer page holds an edit, as the stub's section says.
    function changePrinter(overlay) {
        const page = showPage(overlay, "printerPage");
        stubAdmin.box.printerSection.changed = true;
        return page;
    }

    function leaveDialogOf(overlay) {
        const dialog = findChild(overlay, "leaveDialog");
        verify(!!dialog, "leave dialog");
        return dialog;
    }

    // The buttons are laid out after the dialog opened, and a press before that misses them.
    function answer(dialog, name) {
        const button = findChild(dialog, name);
        verify(!!button, name);
        tryVerify(() => button.width > 0 && button.mapToItem(null, 0, 0).x >= dialog.x);
        mouseClick(button);
    }

    function test_leaving_an_unchanged_page_asks_nothing() {
        const overlay = openOverlay();
        showPage(overlay, "printerPage");
        showPage(overlay, "cameraPage");
        compare(leaveDialogOf(overlay).opened, false);
    }

    function test_leaving_a_changed_page_asks() {
        const overlay = openOverlay();
        const printer = changePrinter(overlay);
        mouseClick(railEntry(overlay, "cameraPage"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        compare(findChild(dialog, "leaveQuestion").text, "Änderungen an Drucker übernehmen?");
        compare(printer.visible, true);
        compare(findChild(overlay.contentItem, "cameraPage").visible, false);
    }

    function test_zurueck_stays() {
        const overlay = openOverlay();
        const printer = changePrinter(overlay);
        mouseClick(railEntry(overlay, "cameraPage"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        answer(dialog, "leaveBack");
        tryCompare(dialog, "opened", false);
        compare(stubAdmin.leaveAnswers, [0]);
        compare(printer.visible, true);
        // A late word that the way is open moves nothing, because Zurück dropped the leave.
        stubAdmin.leaveAllowed();
        compare(printer.visible, true);
    }

    function test_verwerfen_leaves() {
        const overlay = openOverlay();
        changePrinter(overlay);
        mouseClick(railEntry(overlay, "cameraPage"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        answer(dialog, "leaveDiscard");
        tryCompare(dialog, "opened", false);
        compare(stubAdmin.leaveAnswers, [1]);
        tryCompare(findChild(overlay.contentItem, "cameraPage"), "visible", true);
    }

    function test_uebernehmen_leaves_once_allowed() {
        const overlay = openOverlay();
        const printer = changePrinter(overlay);
        mouseClick(railEntry(overlay, "cameraPage"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        answer(dialog, "leaveApply");
        tryCompare(dialog, "opened", false);
        compare(stubAdmin.leaveAnswers, [2]);
        compare(printer.visible, true);
        stubAdmin.leaveAllowed();
        tryCompare(findChild(overlay.contentItem, "cameraPage"), "visible", true);
    }

    function test_lock_and_close_is_guarded() {
        const overlay = openOverlay();
        changePrinter(overlay);
        mouseClick(topBarChild(overlay, "lockAndClose"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        compare(overlay.opened, true);
        answer(dialog, "leaveDiscard");
        tryCompare(overlay, "opened", false);
    }

    function test_the_dialog_s_answers_wait_while_the_menu_is_busy() {
        const overlay = openOverlay();
        changePrinter(overlay);
        mouseClick(railEntry(overlay, "cameraPage"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        stubAdmin.busy = true;
        compare(findChild(dialog, "leaveDiscard").enabled, false);
        compare(findChild(dialog, "leaveApply").enabled, false);
        compare(findChild(dialog, "leaveBack").enabled, true);
    }

    function test_the_open_section_follows_the_page() {
        const overlay = openOverlay();
        compare(stubAdmin.openSection, null);
        showPage(overlay, "printerPage");
        compare(stubAdmin.openSection, stubAdmin.box.printerSection);
        showPage(overlay, "statusPage");
        compare(stubAdmin.openSection, null);
    }

    // Nobody is there to answer, so the menu closes with the question and leaves for nowhere later.
    function test_the_idle_lock_closes_the_leave_dialog() {
        const overlay = openOverlay();
        changePrinter(overlay);
        mouseClick(railEntry(overlay, "cameraPage"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        tryCompare(dialog, "visible", false);
        stubAdmin.unlocked = true;
        overlay.open();
        tryCompare(overlay, "opened", true);
        tryCompare(findChild(overlay.contentItem, "statusPage"), "visible", true);
        compare(dialog.opened, false);
        stubAdmin.leaveAllowed();
        compare(overlay.currentPage, 0);
        compare(findChild(overlay.contentItem, "cameraPage").visible, false);
    }

    function test_a_lock_closes_the_log() {
        const overlay = openOverlay();
        const page = findChild(overlay.contentItem, "statusPage");
        mouseClick(findChild(page, "showLog"));
        const logView = findChild(page, "logView");
        tryCompare(logView, "opened", true);
        stubAdmin.logReads = 0;
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        tryCompare(logView, "visible", false);
        const reads = stubAdmin.logReads;
        wait(2300);
        compare(stubAdmin.logReads, reads);
        stubAdmin.unlocked = true;
    }

    // The list covers the menu, and the question about the page's edits must still open above it.
    function test_switching_from_the_event_list_asks_first() {
        stubAdmin.events = [{ id: "a", name: "Fest", date: "" }, { id: "b", name: "Hochzeit", date: "" }];
        stubAdmin.currentEvent = "a";
        const overlay = openOverlay();
        const page = showPage(overlay, "eventPage");
        compare(stubAdmin.openSection, stubAdmin.event.detailsSection);
        stubAdmin.event.detailsSection.changed = true;
        mouseClick(findChild(page, "otherEvent"));
        const list = findChild(page, "eventList");
        tryCompare(list, "opened", true);
        let entry = null;
        tryVerify(() => {
            entry = findChild(list.contentItem, "event-b");
            return entry !== null && entry.width > 0;
        });
        mouseClick(entry);
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        compare(findChild(dialog, "leaveQuestion").text, "Änderungen an Event übernehmen?");
        compare(stubAdmin.switchedTo, "");
        answer(dialog, "leaveDiscard");
        compare(stubAdmin.leaveAnswers, [1]);
        compare(stubAdmin.switchedTo, "b");
        // The switch is done, so the list has served.
        tryCompare(list, "opened", false);
    }

    // The list covers the top bar, so a refused switch says why inside it and offers the tick there.
    function test_a_refused_switch_shows_in_the_event_list() {
        stubAdmin.boxBroken = true;
        stubAdmin.events = [{ id: "a", name: "Fest", date: "" }, { id: "b", name: "Hochzeit", date: "" }];
        stubAdmin.currentEvent = "a";
        const overlay = openOverlay();
        const page = showPage(overlay, "eventPage");
        mouseClick(findChild(page, "otherEvent"));
        const list = findChild(page, "eventList");
        tryCompare(list, "opened", true);
        const entryOf = id => {
            let entry = null;
            tryVerify(() => {
                entry = findChild(list.contentItem, "event-" + id);
                return entry !== null && entry.width > 0;
            });
            return entry;
        };
        mouseClick(entryOf("b"));
        compare(stubAdmin.switchedTo, "b");
        compare(stubAdmin.currentEvent, "a");
        compare(list.opened, true);
        const problems = findChild(list.contentItem, "listProblems");
        compare(problems.visible, true);
        compare(problemTexts(problems), ["box.json: is kept until it is replaced on purpose"]);
        const tick = findChild(findChild(list.contentItem, "listBrokenBanner"), "replaceBroken");
        compare(tick.visible, true);
        mouseClick(tick);
        compare(stubAdmin.replaceBroken, true);
        mouseClick(entryOf("b"));
        compare(stubAdmin.currentEvent, "b");
        tryCompare(list, "opened", false);
    }

    // A box save also reports the event's problems, which belong to the event's pages and not to Drucker.
    function test_a_refused_save_marks_its_own_page() {
        const overlay = openOverlay();
        const markOf = name => findChild(railEntry(overlay, name), "problemMark");
        stubAdmin.box.printerSection.problems = [{ file: "box.json", line: 0, field: "sessions[0].name", message: "x" }];
        compare(markOf("printerPage").visible, false);
        stubAdmin.box.printerSection.problems = [{ file: "box.json", line: 0, field: "printer.destination", message: "x" }];
        compare(markOf("printerPage").visible, true);
    }

    // A session's page holds its own edits, so the way back to the list asks first, as the rail does.
    function test_a_session_page_brings_its_section_and_asks_before_going_back() {
        stubAdmin.sessions.append({ sessionId: "single", name: "Einzelfoto", color: "#c2185b", printMode: 1, maxCopies: 3,
                                    isCollage: false, templateFile: "", triggers: [], slots: [], availableSlots: [],
                                    captureMode: 0 });
        const overlay = openOverlay();
        const page = showPage(overlay, "sessionsPage");
        compare(stubAdmin.openSection, stubAdmin.sessions.listSection);
        const list = findChild(page, "sessionList");
        tryVerify(() => list.itemAtIndex(0) !== null && list.itemAtIndex(0).width > 0);
        mouseClick(list.itemAtIndex(0));
        compare(page.openedSession, "single");
        compare(stubAdmin.openSection, stubAdmin.sessions.sessionSection);
        stubAdmin.sessions.sessionSection.changed = true;
        const back = findChild(page, "backToSessions");
        tryCompare(back, "visible", true);
        // The save bar comes with the session's page and finds its place on the next frame.
        waitForRendering(page);
        mouseClick(back);
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        compare(findChild(dialog, "leaveQuestion").text, "Änderungen an Session übernehmen?");
        compare(page.openedSession, "single");
        answer(dialog, "leaveDiscard");
        compare(page.openedSession, "");
        compare(stubAdmin.openSection, stubAdmin.sessions.listSection);
    }

    // What a finger cannot hit reliably, each named with where it shows.
    function smallControls(root, where) {
        const small = [];
        const say = (item, what) => small.push("%1: %2 \"%3\" %4".arg(where).arg(item.objectName || String(item)).arg(item.text ?? "").arg(what));
        const visit = item => {
            if (!item.visible)
                return;
            if ((item instanceof T.Button || item instanceof T.TextField || item instanceof T.ComboBox || item instanceof T.SpinBox) && item.height < 56)
                say(item, "is %1 high".arg(item.height));
            if (item instanceof T.SpinBox && item.up.indicator && item.up.indicator.width < 56)
                say(item, "has buttons %1 wide".arg(item.up.indicator.width));
            if ((item instanceof T.Switch || item instanceof T.CheckBox) && item.indicator && item.indicator.height < 40)
                say(item, "has an indicator %1 high".arg(item.indicator.height));
            if (item instanceof T.Slider && item.handle && item.handle.height < 40)
                say(item, "has a handle %1 high".arg(item.handle.height));
            if (item.objectName === "swatch" && (item.width < 56 || item.height < 56))
                say(item, "is %1 × %2".arg(item.width).arg(item.height));
            for (let i = 0; i < item.children.length; ++i)
                visit(item.children[i]);
        };
        visit(root);
        return small;
    }

    // The items are laid out after they show, so the walk waits a little for sizes that are still coming.
    function expectBigEnough(root, where) {
        let small = smallControls(root, where);
        for (let tries = 0; tries < 20 && small.length > 0; ++tries) {
            wait(50);
            small = smallControls(root, where);
        }
        verify(small.length === 0, small.join("; "));
    }

    // A popup's header, content and footer all lie in the item that holds its content.
    function popupRoot(popup) {
        return popup.contentItem.parent;
    }

    // Every control on every page, in the dialogs and the lists that open over the menu, is big enough to tap.
    function test_every_control_is_big_enough() {
        stubAdmin.camera.settings = [
            { id: "iso", label: "ISO", kind: 0, value: "100", choices: ["100", "200"], readOnly: false },
            { id: "flash", label: "Blitz", kind: 1, value: "0", choices: [], readOnly: false },
            { id: "zoom", label: "Zoom", kind: 2, value: "2", choices: ["1", "2", "3"], readOnly: false },
            { id: "owner", label: "Besitzer", kind: 3, value: "Anna", choices: [], readOnly: false },
            { id: "autofocus", label: "Autofokus", kind: 4, value: "", choices: [], readOnly: false }
        ];
        stubAdmin.box.printerEnabled = true;
        stubAdmin.box.wifiEnabled = true;
        stubAdmin.box.downloadEnabled = true;
        stubAdmin.box.storage.append({ targetId: "cloud", url: "https://a/dav", user: "anna", password: "x", caFile: "", saved: true });
        stubAdmin.box.esphome.append({ deviceId: "buzzer-1", kind: 0, url: "http://a.local", saved: true });
        stubAdmin.box.esphome.append({ deviceId: "licht", kind: 1, url: "http://b.local", saved: true });
        stubAdmin.box.buzzerIds = ["buzzer-1"];
        stubAdmin.status.append({ name: "camera", kind: 0, health: 0, detail: "" });
        stubAdmin.events = [{ id: "a", name: "Fest", date: "" }, { id: "b", name: "Hochzeit", date: "2026-11-14" }];
        stubAdmin.currentEvent = "a";
        stubAdmin.sessions.append({ sessionId: "single", name: "Einzelfoto", color: "#c2185b", printMode: 1, maxCopies: 3,
                                    isCollage: true, templateFile: "templates/a.svg", triggers: [], slots: ["a"],
                                    availableSlots: ["a", "b"], captureMode: 0 });
        const overlay = openOverlay();

        for (const name of railOrder)
            expectBigEnough(overlay.contentItem, showPage(overlay, name).objectName);
        const rail = findChild(overlay.contentItem, "rail");
        const entries = collect(rail, child => child instanceof T.ItemDelegate);
        compare(entries.length, railOrder.length);
        for (const entry of entries)
            compare(entry.height, 52, entry.objectName);

        const sessions = showPage(overlay, "sessionsPage");
        const list = findChild(sessions, "sessionList");
        tryVerify(() => list.itemAtIndex(0) !== null && list.itemAtIndex(0).width > 0);
        mouseClick(list.itemAtIndex(0));
        compare(sessions.openedSession, "single");
        expectBigEnough(sessions, "the session page");
        mouseClick(findChild(sessions, "backToSessions"));
        compare(sessions.openedSession, "");

        const eventPage = showPage(overlay, "eventPage");
        mouseClick(findChild(eventPage, "otherEvent"));
        const eventList = findChild(eventPage, "eventList");
        tryCompare(eventList, "opened", true);
        expectBigEnough(popupRoot(eventList), "the event list");
        eventList.close();
        tryCompare(eventList, "visible", false);

        changePrinter(overlay);
        mouseClick(railEntry(overlay, "cameraPage"));
        const dialog = leaveDialogOf(overlay);
        tryCompare(dialog, "opened", true);
        expectBigEnough(popupRoot(dialog), "the leave dialog");
        answer(dialog, "leaveBack");
        tryCompare(dialog, "visible", false);

        overlay.askNewPin();
        const pin = findChild(overlay, "newPinPopup");
        tryCompare(pin, "opened", true);
        expectBigEnough(popupRoot(pin), "the new PIN pad");
        pin.close();
        tryCompare(pin, "visible", false);

        // The banners show their tick and their button only while they are needed.
        stubAdmin.boxBroken = true;
        stubAdmin.pinSet = false;
        tryCompare(topBarChild(overlay, "pinBanner"), "visible", true);
        expectBigEnough(findChild(overlay.contentItem, "topBar"), "the top bar with both banners");
    }
}
