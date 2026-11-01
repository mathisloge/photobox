// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How every device is doing, and the newest log lines.
ColumnLayout {
    id: page

    required property var admin
    readonly property var kindNames: [qsTr("Kamera"), qsTr("Drucker"), qsTr("Speicherziel"), qsTr("Buzzer"), qsTr("Kameralicht"), qsTr("Handy-Download")]
    readonly property var healthColors: ["orange", "green", "red"]

    spacing: 12

    ListView {
        objectName: "statusList"
        Layout.fillWidth: true
        Layout.preferredHeight: contentHeight
        interactive: false
        model: page.admin.status

        delegate: RowLayout {
            id: row

            required property string name
            required property int kind
            required property int health
            required property string detail

            spacing: 12

            // The label next to it names the device, and the colour alone tells a screen reader nothing.
            Rectangle {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                radius: 8
                color: page.healthColors[row.health]
                Accessible.ignored: true
            }
            Label {
                text: qsTr("%1: %2").arg(page.kindNames[row.kind]).arg(row.name)
            }
            Label {
                text: row.detail
                opacity: 0.7
            }
        }
    }

    Label {
        text: qsTr("Protokoll")
    }

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true

        TextArea {
            objectName: "log"
            readOnly: true
            font.family: "monospace"
            text: page.admin.logLines.join("\n")
        }
    }

    // The log changes all the time, so the page reads it again while it shows.
    Timer {
        interval: 2000
        repeat: true
        triggeredOnStart: true
        running: page.visible
        onTriggered: page.admin.refreshLog()
    }
}
