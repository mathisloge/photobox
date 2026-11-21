// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The pad that opens the menu. Each message has a fixed place, so the keys never move under a finger.
ColumnLayout {
    id: lock

    property int lockedSeconds: 0
    // Set by the menu when a PIN was wrong. The next key or a lockout clears it.
    property bool wrongPin: false
    // box.json cannot be read, so its PIN is unknown and no PIN can open the menu.
    property bool repairNeeded: false

    signal entered(string pin)
    signal back

    // Forgets the digits and the message, so the next person starts afresh.
    function clear() {
        pad.clear();
        wrongPin = false;
    }

    spacing: 16
    onLockedSecondsChanged: wrongPin = false

    Label {
        objectName: "repairNeeded"
        Layout.alignment: Qt.AlignHCenter
        Layout.maximumWidth: 480
        visible: lock.repairNeeded
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("box.json lässt sich nicht lesen und muss von Hand repariert werden, bevor sich das Menü öffnen lässt.")
    }
    PinPad {
        id: pad
        objectName: "pinPad"
        Layout.alignment: Qt.AlignHCenter
        visible: !lock.repairNeeded
        lockedSeconds: lock.lockedSeconds
        onTypedChanged: {
            if (typed !== "")
                lock.wrongPin = false;
        }
        onEntered: pin => lock.entered(pin)
    }
    Label {
        objectName: "wrongPin"
        Layout.alignment: Qt.AlignHCenter
        visible: !lock.repairNeeded
        text: lock.wrongPin && lock.lockedSeconds === 0 ? qsTr("Falsche PIN") : ""
        StyleVariation.variations: ["danger"]
    }
    Button {
        Layout.alignment: Qt.AlignHCenter
        text: qsTr("Zurück")
        onClicked: lock.back()
    }
}
