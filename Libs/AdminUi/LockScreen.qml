// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The pad that opens the menu. Each message has a fixed place, so the keys never move under a finger.
ColumnLayout {
    id: lock

    property int lockedSeconds: 0
    // Set by the menu when a PIN was wrong. The next key or a lockout clears it.
    property bool wrongPin: false

    signal entered(string pin)
    signal back

    // Forgets the digits and the message, so the next person starts afresh.
    function clear() {
        pad.clear();
        wrongPin = false;
    }

    spacing: 16
    onLockedSecondsChanged: wrongPin = false

    PinPad {
        id: pad
        objectName: "pinPad"
        Layout.alignment: Qt.AlignHCenter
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
        text: lock.wrongPin && lock.lockedSeconds === 0 ? qsTr("Falsche PIN") : ""
        color: "red"
    }
    Button {
        Layout.alignment: Qt.AlignHCenter
        text: qsTr("Zurück")
        onClicked: lock.back()
    }
}
