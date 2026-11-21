// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// Saves or takes back what the page's section holds, and says what its last save left.
ColumnLayout {
    id: bar

    required property var admin
    required property var page
    readonly property var section: bar.page.section
    // A save that rebuilds the devices waits until the guests are done. Only the bar of the section that saves says so.
    readonly property bool waiting: bar.section.saving && bar.admin.waitingForGuests
    readonly property bool editable: bar.section.changed && !bar.section.busy
    // A problem of another page's field shows on that page. One without a field belongs to this save.
    readonly property var ownProblems: bar.section.problems.filter(problem => problem.field === "" || bar.page.claimsField(problem.field))

    spacing: 8

    ProblemList {
        objectName: "saveProblems"
        Layout.fillWidth: true
        Layout.maximumHeight: 120
        problems: bar.ownProblems
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            // The label is the page's title, which is no markup.
            Label {
                objectName: "saveNote"
                Layout.fillWidth: true
                visible: bar.waiting || bar.section.changed
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: bar.waiting ? qsTr("Wartet, bis die Gäste fertig sind …") : qsTr("Geändert: %1").arg(bar.section.label)
            }
            Label {
                objectName: "guestNote"
                Layout.fillWidth: true
                visible: bar.section.changed && bar.section.waitsForGuests && !bar.waiting
                elide: Text.ElideRight
                opacity: 0.7
                text: qsTr("Gilt, sobald die Gäste fertig sind")
            }
        }
        BusyIndicator {
            running: bar.section.busy
            visible: running
        }
        Button {
            objectName: "discardChanges"
            text: qsTr("Verwerfen")
            enabled: bar.editable
            onClicked: bar.section.discard()
        }
        Button {
            objectName: "applyChanges"
            text: qsTr("Übernehmen")
            enabled: bar.editable
            StyleVariation.variations: ["primary"]
            onClicked: bar.section.apply()
        }
    }
}
