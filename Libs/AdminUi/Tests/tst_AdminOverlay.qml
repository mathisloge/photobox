// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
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

    // Stands in for the admin view model. It counts the touches and the applies.
    QtObject {
        id: stubAdmin
        property bool unlocked: true
        property int lockedSeconds: 0
        property bool pinSet: true
        property bool boxBroken: false
        property bool eventBroken: false
        property bool repairNeeded: false
        property var appliedWith: undefined
        property bool busy: false
        property bool waitingForGuests: false
        property var problems: []
        property var fieldProblems: ({})
        property url stickFolder: "file:///media"
        property bool importing: false
        property QtObject collage: QtObject {
            property bool previewing: false
            property string session: ""
            property string preview: ""
            property string problem: ""
            function useTemplate(row, path) {}
            function readTemplateSlots(row) {}
            function previewSession(row) {}
        }
        property QtObject camera: QtObject {
            property var settings: []
            property string problem: ""
            property bool keepingFails: false
            function refresh() {}
            function apply(id, value) {}
            function focusNow() {}
        }
        signal imported(string relative_path, int place)
        signal importFailed(string message)
        function importFile(file, place) {}
        property QtObject box: QtObject {
            property bool keepPhotosOnCamera: false
            property bool wifiEnabled: false
            property string wifiSsid: ""
            property string wifiPassword: ""
            property bool downloadEnabled: false
            property string downloadAddress: ""
            property int downloadPort: 8080
            property var addresses: []
            property bool printerEnabled: false
            property string printerDestination: ""
            property var printerQueues: []
            property var paperSizes: []
            property string paperSize: ""
            property string printerProblem: ""
            property var buzzerIds: []
            property ListModel esphome: ListModel {}
            property ListModel storage: ListModel {}
            function refreshAddresses() {}
            function refreshPrinters() {}
            function choosePaper(media) {}
            function useAddress(ipv4) {}
        }
        property QtObject event: QtObject {
            property string name: "Hochzeit"
            property string date: "2026-11-14"
            property int countdown: 3
            property int previewDuration: 6
            property int printConfirmDelay: 5
            property int downloadDuration: 45
            property int shotPreviewDuration: 2
            property int nextShotTimeout: 60
            property int captureTimeout: 15
            property color paperColor: "#f2e9dc"
            property color inkColor: "#2b1d17"
            property color accentColor: "#c2185b"
            property string titleFont: ""
        }
        property var events: []
        property string currentEvent: ""
        property ListModel sessions: ListModel {}
        property ListModel status: ListModel {
            property var peripheralHealth: ({})
            property var targetWaiting: ({})
        }
        property var logLines: []
        property int touches: 0
        property int applies: 0
        property string newPin: ""
        function touch() {
            touches += 1;
        }
        function apply(replace) {
            applies += 1;
            appliedWith = replace;
        }
        function lock() {
            unlocked = false;
        }
        function unlock(pin) {
            unlocked = !pinSet || pin === "2468";
            return unlocked;
        }
        function problemFor(field) {
            return "";
        }
        function discard() {}
        function refreshLog() {}
        function setPin(pin, replace) {
            newPin = pin;
        }
        function switchEvent(id, replace) {}
        function createEvent(name, date, replace) {}
    }

    Component {
        id: overlayComponent
        AdminOverlay {
            admin: stubAdmin
        }
    }

    function findButton(item, label) {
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
        stubAdmin.eventBroken = false;
        stubAdmin.repairNeeded = false;
        stubAdmin.appliedWith = undefined;
        stubAdmin.unlocked = true;
        stubAdmin.pinSet = true;
        stubAdmin.problems = [];
        stubAdmin.touches = 0;
        stubAdmin.applies = 0;
        stubAdmin.newPin = "";
        stubAdmin.box.storage.clear();
    }

    function problemTexts(overlay) {
        const texts = [];
        const visit = item => {
            if (item.objectName === "problem")
                texts.push(item.text);
            for (let i = 0; i < item.children.length; ++i)
                visit(item.children[i]);
        };
        visit(overlay.contentItem);
        return texts;
    }

    function typePin(pad, pin) {
        for (const digit of pin)
            mouseClick(findChild(pad, "key" + digit));
        mouseClick(findChild(pad, "keyOk"));
    }

    // The idle lock must not fire while the admin taps buttons, so a press on a control counts as a touch.
    function test_a_press_on_a_button_counts_as_a_touch() {
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        const apply = findButton(overlay.contentItem, qsTr("Übernehmen"));
        verify(apply);
        mouseClick(apply);
        compare(stubAdmin.applies, 1);
        verify(stubAdmin.touches > 0);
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

    // A refused Apply says why, even for a field no page shows.
    function test_every_problem_is_listed_with_its_place() {
        stubAdmin.problems = [{ file: "", line: 0, field: "camera.iso", message: "is not a known value" },
                              { file: "box.json", line: 3, field: "", message: "is not valid JSON" }];
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        const texts = problemTexts(overlay);
        verify(texts.includes("camera.iso: is not a known value"), texts);
        verify(texts.includes("box.json:3: is not valid JSON"), texts);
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
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        const eventPage = findChild(overlay.contentItem, "eventPage");
        verify(!!eventPage, "Object exists");
        compare(eventPage.enabled, false);
        compare(findChild(overlay.contentItem, "sessionsPage").enabled, false);
        compare(findChild(overlay.contentItem, "setPin").enabled, false);
        stubAdmin.busy = false;
        compare(eventPage.enabled, true);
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

    function test_a_broken_event_is_replaced_only_when_ticked() {
        stubAdmin.eventBroken = true;
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        compare(findChild(overlay.contentItem, "brokenBanner").visible, true);
        const apply = findButton(overlay.contentItem, qsTr("Übernehmen"));
        mouseClick(apply);
        compare(stubAdmin.appliedWith, false);
        mouseClick(findChild(overlay.contentItem, "replaceBroken"));
        mouseClick(apply);
        compare(stubAdmin.appliedWith, true);
    }

    // The menu is a popup that fills the screen, so the question must open above it to be reachable.
    function test_the_question_about_a_target_can_be_answered_over_the_menu() {
        const targets = stubAdmin.box.storage;
        targets.append({ targetId: "cloud", url: "https://a/dav", user: "anna", password: "x", caFile: "", saved: true });
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        findChild(overlay, "tabs").currentIndex = 5;
        const list = findChild(overlay, "targetList");
        verify(!!list, "Object exists");
        tryVerify(() => list.itemAt(0) !== null);
        mouseClick(findChild(list.itemAt(0), "removeTarget"));
        const dialog = findChild(overlay, "confirmRemove");
        verify(!!dialog, "Object exists");
        tryCompare(dialog, "opened", true);
        mouseClick(dialog.standardButton(Dialog.Ok));
        tryCompare(targets, "count", 0);
    }

    // Both lie on the window's overlay, where guests could answer them or browse the box's files.
    function test_locking_closes_the_dialogs_of_a_page_too() {
        const targets = stubAdmin.box.storage;
        targets.append({ targetId: "cloud", url: "https://a/dav", user: "anna", password: "x", caFile: "", saved: true });
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        findChild(overlay, "tabs").currentIndex = 5;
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
        const pick = findChild(list.itemAt(0), "pickCertificate");
        const dialog = findChild(pick, "fileDialog");
        mouseClick(pick);
        tryCompare(dialog, "visible", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
        tryCompare(dialog, "visible", false);
    }

    // Every tab must show its own page, in the order the tabs name them.
    function test_each_tab_shows_its_page() {
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        const tabs = findChild(overlay.contentItem, "tabs");
        tabs.currentIndex = 2;
        tryCompare(findChild(overlay.contentItem, "wifiPage"), "visible", true);
        tabs.currentIndex = 6;
        tryCompare(findChild(overlay.contentItem, "cameraPage"), "visible", true);
        tabs.currentIndex = 7;
        tryCompare(findChild(overlay.contentItem, "statusPage"), "visible", true);
        compare(findChild(overlay.contentItem, "wifiPage").visible, false);
    }

    function test_locking_closes_the_menu() {
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
    }
}
