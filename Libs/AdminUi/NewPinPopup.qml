// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// Asks for a new PIN twice, because a typo would lock the admin out of a box without a keyboard.
Popup {
    id: popup

    // "first" until the PIN was typed once, then "repeat".
    property string stage: "first"
    // "", "short" or "mismatch". There is only one, so only one message shows.
    property string error: ""
    readonly property string errorText: {
        if (popup.error === "short")
            return qsTr("Mindestens 4 Ziffern");
        if (popup.error === "mismatch")
            return qsTr("Die PINs stimmen nicht überein, bitte noch einmal");
        return "";
    }
    property string firstPin: ""

    // Both entries were the same.
    signal chosen(string pin)
    // Any press in the popup, which lies outside the menu that counts the touches.
    signal touched

    function take(pin) {
        if (pin.length < 4) {
            error = "short";
            return;
        }
        if (stage === "first") {
            firstPin = pin;
            stage = "repeat";
            error = "";
            return;
        }
        const same = pin === firstPin;
        firstPin = "";
        stage = "first";
        error = same ? "" : "mismatch";
        if (!same)
            return;
        chosen(pin);
        close();
    }

    parent: QQC.Overlay.overlay
    anchors.centerIn: parent
    modal: true
    padding: 24
    // It lies on the window's overlay, outside the menu that sets the size.
    font.pixelSize: 20
    onClosed: {
        stage = "first";
        error = "";
        firstPin = "";
        pad.clear();
    }

    contentItem: Item {
        implicitWidth: column.implicitWidth
        implicitHeight: column.implicitHeight

        ColumnLayout {
            id: column
            anchors.fill: parent
            spacing: 12
            Label {
                objectName: "newPinTitle"
                Layout.alignment: Qt.AlignHCenter
                text: popup.stage === "first" ? qsTr("Neue PIN, 4 bis 8 Ziffern") : qsTr("PIN wiederholen")
            }
            PinPad {
                id: pad
                objectName: "newPin"
                Layout.alignment: Qt.AlignHCenter
                onEntered: pin => popup.take(pin)
            }
            // One fixed line for the one message, so the keys stay where they are.
            Label {
                objectName: "newPinError"
                Layout.alignment: Qt.AlignHCenter
                text: popup.errorText
                StyleVariation.variations: ["danger"]
            }
            Button {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Abbrechen")
                onClicked: popup.close()
            }
        }

        TouchWatcher {
            anchors.fill: parent
            z: 1
            onTouched: popup.touched()
        }
    }
}
