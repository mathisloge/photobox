// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Admin

TestCase {
    id: testCase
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
        property bool busy: false
        property bool waitingForGuests: false
        property var problems: []
        property string eventName: "Hochzeit"
        property string eventDate: "2026-11-14"
        property int countdown: 3
        property int previewDuration: 6
        property int printConfirmDelay: 5
        property var events: []
        property string currentEvent: ""
        property ListModel sessions: ListModel {}
        property ListModel status: ListModel {}
        property var logLines: []
        property int touches: 0
        property int applies: 0
        function touch() {
            touches += 1;
        }
        function applyEvent() {
            applies += 1;
        }
        function lock() {
            unlocked = false;
        }
        function unlock(pin) {
            unlocked = true;
            return true;
        }
        function problemFor(field) {
            return "";
        }
        function discard() {}
        function refreshLog() {}
        function setPin(pin, replace) {}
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
        stubAdmin.unlocked = true;
        stubAdmin.touches = 0;
        stubAdmin.applies = 0;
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

    function test_locking_closes_the_menu() {
        const overlay = createTemporaryObject(overlayComponent, testCase);
        overlay.open();
        tryCompare(overlay, "opened", true);
        stubAdmin.unlocked = false;
        tryCompare(overlay, "opened", false);
    }
}
