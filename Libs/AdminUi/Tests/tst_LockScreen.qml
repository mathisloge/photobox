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
    name: "LockScreen"
    when: windowShown
    visible: true
    width: 500
    height: 600

    Component {
        id: lockComponent
        LockScreen {
            width: 400
            height: 500
        }
    }

    function keyPosition(lock) {
        return findChild(lock, "key5").mapToItem(null, 0, 0);
    }

    function test_the_next_key_clears_a_wrong_pin() {
        const lock = createTemporaryObject(lockComponent, testCase, { wrongPin: true });
        const message = findChild(lock, "wrongPin");
        compare(message.text, qsTr("Falsche PIN"));
        mouseClick(findChild(lock, "key1"));
        compare(message.text, "");
    }

    // The view model starts the lockout inside the call that says the PIN was wrong, so the menu sets the
    // message after the lockout began. It must not come back by itself once the lockout is over.
    function test_a_lockout_clears_a_wrong_pin() {
        const lock = createTemporaryObject(lockComponent, testCase);
        lock.lockedSeconds = 30;
        lock.wrongPin = true;
        compare(findChild(lock, "wrongPin").text, "");
        lock.lockedSeconds = 29;
        lock.lockedSeconds = 0;
        compare(findChild(lock, "wrongPin").text, "");
    }

    function test_a_box_file_that_cannot_be_read_shows_no_pad() {
        const lock = createTemporaryObject(lockComponent, testCase, { repairNeeded: true });
        compare(findChild(lock, "repairNeeded").visible, true);
        compare(findChild(lock, "pinPad").visible, false);
    }

    function test_the_keys_stay_put_when_a_message_shows() {
        const lock = createTemporaryObject(lockComponent, testCase);
        const before = keyPosition(lock);
        lock.wrongPin = true;
        compare(findChild(lock, "wrongPin").text, qsTr("Falsche PIN"));
        lock.lockedSeconds = 30;
        const after = keyPosition(lock);
        compare(after.x, before.x);
        compare(after.y, before.y);
    }
}
