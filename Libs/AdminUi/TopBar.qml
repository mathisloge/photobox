// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// What concerns the whole box: the running event, the held sessions, the way out, broken files, a missing PIN
// and the problems no page claims. The banners and the problems take a strip under the bar only while they show.
ColumnLayout {
    id: bar

    required property var admin
    required property list<Item> pages
    // A problem no page claims, such as a syntax error, would otherwise show nowhere.
    readonly property var unclaimed: bar.admin.problems.filter(problem => !bar.pages.some(page => page.claimsField(problem.field)))

    signal closeAsked
    signal pinAsked

    spacing: 8

    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 72
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        spacing: 16

        // The saved name, so typing a new one does not move the bar. It comes from a file, so it is no markup.
        Label {
            objectName: "eventName"
            Layout.fillWidth: true
            text: bar.admin.eventName
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 26
            font.weight: Font.Medium
        }
        Label {
            objectName: "pausedNote"
            visible: bar.admin.unlocked
            text: qsTr("Neue Sessions pausiert")
            opacity: 0.7
        }
        // Switching or creating an event waits as well, so the note sits here and not on a page.
        Label {
            objectName: "waitingNote"
            visible: bar.admin.waitingForGuests
            text: qsTr("Wartet, bis die Gäste fertig sind …")
        }
        Button {
            objectName: "lockAndClose"
            text: qsTr("Sperren && schließen")
            onClicked: bar.closeAsked()
        }
    }

    // A broken file is kept until the admin allows replacing it on the next save of that file.
    RowLayout {
        objectName: "brokenBanner"
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        visible: bar.admin.boxBroken || bar.admin.eventBroken
        spacing: 16

        Label {
            visible: bar.admin.boxBroken
            text: qsTr("box.json konnte nicht gelesen werden")
            StyleVariation.variations: ["danger"]
        }
        Label {
            visible: bar.admin.eventBroken
            text: qsTr("Die Datei dieses Events konnte nicht gelesen werden")
            StyleVariation.variations: ["danger"]
        }
        CheckBox {
            objectName: "replaceBroken"
            text: qsTr("Beim nächsten Speichern ersetzen")
            checked: bar.admin.replaceBroken
            onToggled: bar.admin.replaceBroken = checked
        }
    }
    RowLayout {
        objectName: "pinBanner"
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        visible: !bar.admin.pinSet
        spacing: 16

        Label {
            text: qsTr("Bitte eine PIN festlegen")
        }
        // The same pad as for unlocking, so a box without a keyboard can set one.
        Button {
            objectName: "setPin"
            text: qsTr("PIN festlegen")
            enabled: !bar.admin.busy
            onClicked: bar.pinAsked()
        }
    }
    ProblemList {
        objectName: "unclaimedProblems"
        Layout.fillWidth: true
        Layout.maximumHeight: 120
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        problems: bar.unclaimed
    }
}
