// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// How every device is doing, and the newest log lines.
AdminPage {
    id: page

    readonly property var kindNames: [qsTr("Kamera"), qsTr("Drucker"), qsTr("Speicherziel"), qsTr("Buzzer"), qsTr("Kameralicht"), qsTr("Handy-Download"), qsTr("Fotos")]
    readonly property var healthColors: ["orange", "green", "red"]

    title: qsTr("Status")
    group: qsTr("Am Abend")
    // Every device's health shows here, so any device in Error marks the page.
    deviceAlarm: page.admin.status.errorKinds.length > 0
    // The status stays usable while a change runs.
    editing: false
    scrolls: false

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

            width: ListView.view.width
            spacing: 12

            // The label next to it names the device, and the colour alone tells a screen reader nothing.
            Rectangle {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                radius: 8
                color: page.healthColors[row.health]
                Accessible.ignored: true
            }
            // Names and details come from box.json and the devices, so they are never read as markup.
            // A long name gives way as well, so the row never runs past the page.
            Label {
                Layout.maximumWidth: row.width / 2
                text: qsTr("%1: %2").arg(page.kindNames[row.kind]).arg(row.name)
                textFormat: Text.PlainText
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: row.detail
                textFormat: Text.PlainText
                elide: Text.ElideRight
                opacity: 0.7
            }
        }
    }

    Label {
        text: qsTr("Protokoll")
    }

    // The newest line comes first. While the admin reads further down, the list holds still.
    ListView {
        id: log
        objectName: "log"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        reuseItems: true
        // The style draws a scroll bar even when every line fits.
        ScrollBar.vertical: ScrollBar {
            visible: log.contentHeight > log.height
        }
        delegate: Label {
            required property string modelData
            width: ListView.view.width
            text: modelData
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.family: "monospace"
        }
    }
    Binding {
        target: log
        property: "model"
        value: page.admin.logLines
        when: log.atYBeginning
        restoreMode: Binding.RestoreNone
    }

    // The log changes all the time, so the page reads it again while it shows. The menu reads the devices' rows.
    Timer {
        interval: 2000
        repeat: true
        triggeredOnStart: true
        running: page.visible
        onTriggered: page.admin.refreshLog()
    }
}
