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
    name: "NewPinPopup"
    when: windowShown
    visible: true
    width: 800
    height: 700

    Component {
        id: popupComponent
        NewPinPopup {}
    }

    Component {
        id: spyComponent
        SignalSpy {}
    }

    function openPopup() {
        const popup = createTemporaryObject(popupComponent, testCase);
        verify(!!popup, "Component exists");
        popup.open();
        tryCompare(popup, "opened", true);
        return popup;
    }

    function typePin(popup, pin) {
        for (const digit of pin)
            mouseClick(findChild(popup.contentItem, "key" + digit));
        mouseClick(findChild(popup.contentItem, "keyOk"));
    }

    function keyPosition(popup) {
        const key = findChild(popup.contentItem, "key5");
        return key.mapToItem(null, 0, 0);
    }

    function test_the_pin_counts_once_it_was_typed_twice() {
        const popup = openPopup();
        const chosen = createTemporaryObject(spyComponent, testCase, { target: popup, signalName: "chosen" });
        typePin(popup, "1357");
        compare(chosen.count, 0);
        compare(findChild(popup.contentItem, "newPinTitle").text, qsTr("PIN wiederholen"));
        typePin(popup, "1357");
        compare(chosen.count, 1);
        compare(chosen.signalArguments[0][0], "1357");
        tryCompare(popup, "opened", false);
    }

    function test_only_the_latest_mistake_shows() {
        const popup = openPopup();
        const error = findChild(popup.contentItem, "newPinError");
        typePin(popup, "1357");
        typePin(popup, "1358");
        compare(error.text, qsTr("Die PINs stimmen nicht überein, bitte noch einmal"));
        typePin(popup, "12");
        compare(error.text, qsTr("Mindestens 4 Ziffern"));
        typePin(popup, "2468");
        compare(error.text, "");
    }

    // A message must not move the keys, or the next tap lands on another digit.
    function test_the_keys_stay_put_when_a_message_shows() {
        const popup = openPopup();
        const before = keyPosition(popup);
        typePin(popup, "12");
        compare(findChild(popup.contentItem, "newPinError").text, qsTr("Mindestens 4 Ziffern"));
        const after = keyPosition(popup);
        compare(after.x, before.x);
        compare(after.y, before.y);
    }

    function test_closing_starts_over() {
        const popup = openPopup();
        typePin(popup, "1357");
        popup.close();
        tryCompare(popup, "opened", false);
        popup.open();
        tryCompare(popup, "opened", true);
        compare(findChild(popup.contentItem, "newPinTitle").text, qsTr("Neue PIN, 4 bis 8 Ziffern"));
    }
}
