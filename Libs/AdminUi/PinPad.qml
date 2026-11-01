// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Digits for the admin PIN. The digits typed show as dots, never as numbers.
Item {
    id: pad

    // While this counts down, the keys do nothing.
    property int lockedSeconds: 0
    property string typed: ""
    readonly property int maxDigits: 8

    signal entered(string pin)

    function type(digit) {
        if (typed.length < maxDigits)
            typed += digit;
    }

    // Forgets the digits typed, so the next person starts with an empty pad.
    function clear() {
        typed = "";
    }

    implicitWidth: 360
    implicitHeight: column.implicitHeight

    ColumnLayout {
        id: column
        anchors.fill: parent
        spacing: 16

        Label {
            objectName: "dots"
            Layout.alignment: Qt.AlignHCenter
            text: "●".repeat(pad.typed.length)
            font.pixelSize: 40
        }

        // Always there, so the keys below it do not move when a lockout starts.
        Label {
            objectName: "lockedLabel"
            Layout.alignment: Qt.AlignHCenter
            text: pad.lockedSeconds > 0 ? qsTr("Gesperrt für %1 s").arg(pad.lockedSeconds) : ""
        }

        GridLayout {
            objectName: "keys"
            Layout.alignment: Qt.AlignHCenter
            columns: 3
            enabled: pad.lockedSeconds === 0

            Repeater {
                model: ["1", "2", "3", "4", "5", "6", "7", "8", "9"]
                delegate: Button {
                    required property string modelData
                    objectName: "key" + modelData
                    text: modelData
                    onClicked: pad.type(modelData)
                }
            }

            Button {
                objectName: "keyDelete"
                text: qsTr("Löschen")
                onClicked: pad.typed = pad.typed.slice(0, -1)
            }

            Button {
                objectName: "key0"
                text: "0"
                onClicked: pad.type("0")
            }

            Button {
                objectName: "keyOk"
                text: qsTr("OK")
                onClicked: {
                    pad.entered(pad.typed);
                    pad.typed = "";
                }
            }
        }
    }
}
