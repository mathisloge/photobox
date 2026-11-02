// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How the event looks to guests: its colours and the font of its name.
ColumnLayout {
    id: fields

    required property var admin
    readonly property var event: admin.event
    property string fontProblem: ""

    spacing: 8

    ThemeColorRow {
        objectName: "paperColor"
        Layout.fillWidth: true
        label: qsTr("Papier")
        value: fields.event.paperColor
        onPicked: value => fields.event.paperColor = value
    }
    ThemeColorRow {
        objectName: "inkColor"
        Layout.fillWidth: true
        label: qsTr("Schrift")
        value: fields.event.inkColor
        onPicked: value => fields.event.inkColor = value
    }
    ThemeColorRow {
        objectName: "accentColor"
        Layout.fillWidth: true
        label: qsTr("Akzent")
        value: fields.event.accentColor
        onPicked: value => fields.event.accentColor = value
    }
    RowLayout {
        Layout.fillWidth: true

        FilePickButton {
            objectName: "pickFont"
            admin: fields.admin
            place: 2
            nameFilters: [qsTr("Schriften (*.ttf *.otf)")]
            text: qsTr("Schrift für den Namen wählen …")
            onClicked: copyProblem.text = ""
            onCopied: relativePath => fields.event.titleFont = relativePath
            onCopyFailed: message => copyProblem.text = message
        }
        // The name comes from a file on a stick, so it is never read as markup.
        Label {
            objectName: "titleFont"
            Layout.fillWidth: true
            text: fields.event.titleFont !== "" ? fields.event.titleFont : qsTr("Schrift der Box")
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
        Button {
            objectName: "clearFont"
            text: qsTr("Zurücksetzen")
            visible: fields.event.titleFont !== ""
            onClicked: fields.event.titleFont = ""
        }
    }
    FieldProblem {
        id: copyProblem
        objectName: "fontCopyProblem"
        Layout.fillWidth: true
    }
    FieldProblem {
        objectName: "fontProblem"
        Layout.fillWidth: true
        text: fields.fontProblem
    }
}
