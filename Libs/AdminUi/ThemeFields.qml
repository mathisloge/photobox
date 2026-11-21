// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// How the event looks to guests: its colours and the font of its name.
ColumnLayout {
    id: fields

    required property var admin
    // The page that marks the captions of unsaved edits, or null where nothing is marked.
    property var page: null
    readonly property var event: admin.event
    property string fontProblem: ""

    function isChanged(field) {
        return fields.page ? fields.page.isChanged(field) : false;
    }

    spacing: 8

    ThemeColorRow {
        objectName: "paperColor"
        Layout.fillWidth: true
        label: qsTr("Papier")
        changed: fields.isChanged("theme.paper")
        value: fields.event.paperColor
        onPicked: value => fields.event.paperColor = value
    }
    ThemeColorRow {
        objectName: "inkColor"
        Layout.fillWidth: true
        label: qsTr("Schrift")
        changed: fields.isChanged("theme.ink")
        value: fields.event.inkColor
        onPicked: value => fields.event.inkColor = value
    }
    ThemeColorRow {
        objectName: "accentColor"
        Layout.fillWidth: true
        label: qsTr("Akzent")
        changed: fields.isChanged("theme.accent")
        value: fields.event.accentColor
        onPicked: value => fields.event.accentColor = value
    }
    FieldLabel {
        objectName: "fontLabel"
        text: qsTr("Schrift des Namens")
        changed: fields.isChanged("theme.title_font")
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
