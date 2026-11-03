// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Makes a session a collage: its template, which slots it fills in which order, and a look at the result.
ColumnLayout {
    id: editor

    required property var admin
    readonly property var collage: admin.collage
    // A row of the session model, or anything else with the same roles to read and write.
    required property var session
    required property int rowIndex
    // What validation says about the template and the slots.
    property string templateProblem: ""
    property string slotsProblem: ""

    readonly property bool isCollage: session?.isCollage ?? false
    readonly property var chosen: Array.from(session?.slots ?? [])
    readonly property var available: Array.from(session?.availableSlots ?? [])
    // The chosen ones in their order, then the rest, so one left out can come back.
    readonly property var slotRows: chosen.concat(available.filter(id => !chosen.includes(id)))
    readonly property bool answerIsOurs: collage.session !== "" && collage.session === session?.sessionId

    function readSlots() {
        if (visible && isCollage && available.length === 0)
            collage.readTemplateSlots(rowIndex);
    }

    function setChosen(id, on) {
        session.slots = on ? chosen.concat([id]) : chosen.filter(other => other !== id);
    }

    function moveChosen(id, step) {
        const moved = chosen.slice();
        const from = moved.indexOf(id);
        if (from < 0)
            return;
        moved.splice(from, 1);
        moved.splice(from + step, 0, id);
        session.slots = moved;
    }

    // The list of slots is not saved, so it is read from the template when the editor comes into view.
    onVisibleChanged: readSlots()
    Component.onCompleted: readSlots()

    RowLayout {
        Layout.fillWidth: true

        FilePickButton {
            objectName: "pickTemplate"
            admin: editor.admin
            place: 0
            nameFilters: [qsTr("Collage-Vorlagen (*.svg)")]
            text: qsTr("Collage-Vorlage wählen")
            onClicked: copyProblem.text = ""
            onCopied: relativePath => editor.collage.useTemplate(editor.rowIndex, relativePath)
            onCopyFailed: message => copyProblem.text = message
        }
        Button {
            objectName: "noCollage"
            text: qsTr("Keine Collage")
            visible: editor.isCollage
            onClicked: editor.session.templateFile = ""
        }
        FilePickButton {
            objectName: "pickCollageFont"
            admin: editor.admin
            place: 2
            visible: editor.isCollage
            nameFilters: [qsTr("Schriften (*.ttf *.otf)")]
            text: qsTr("Schrift für die Vorlage hinzufügen …")
            onClicked: {
                copyProblem.text = "";
                addedFont.text = "";
            }
            onCopied: relativePath => addedFont.text = qsTr("Hinzugefügt: %1").arg(relativePath)
            onCopyFailed: message => copyProblem.text = message
        }
    }
    Label {
        id: addedFont
        objectName: "addedFont"
        Layout.fillWidth: true
        visible: text !== ""
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    FieldProblem {
        id: copyProblem
        objectName: "copyProblem"
        Layout.fillWidth: true
    }
    FieldProblem {
        objectName: "templateProblem"
        Layout.fillWidth: true
        text: editor.templateProblem
    }
    ColumnLayout {
        objectName: "collageFields"
        Layout.fillWidth: true
        visible: editor.isCollage

        Switch {
            objectName: "captureMode"
            text: qsTr("Jedes Foto erst nach einem Druck auf den Buzzer")
            checked: (editor.session?.captureMode ?? 0) === 1
            onToggled: editor.session.captureMode = checked ? 1 : 0
        }
        Repeater {
            objectName: "slotList"
            model: editor.slotRows

            delegate: RowLayout {
                id: slotRow

                required property string modelData
                readonly property int place: editor.chosen.indexOf(modelData)

                Layout.fillWidth: true

                // A template's id can be long, and the buttons after it must stay reachable.
                CheckBox {
                    objectName: "slotOn"
                    Layout.fillWidth: true
                    clip: true
                    text: slotRow.modelData
                    checked: slotRow.place >= 0
                    onToggled: editor.setChosen(slotRow.modelData, checked)
                }
                Button {
                    objectName: "slotUp"
                    text: qsTr("↑", "take this photo earlier")
                    enabled: slotRow.place > 0
                    onClicked: editor.moveChosen(slotRow.modelData, -1)
                }
                Button {
                    objectName: "slotDown"
                    text: qsTr("↓", "take this photo later")
                    enabled: slotRow.place >= 0 && slotRow.place < editor.chosen.length - 1
                    onClicked: editor.moveChosen(slotRow.modelData, 1)
                }
            }
        }
        FieldProblem {
            objectName: "slotsProblem"
            Layout.fillWidth: true
            text: editor.slotsProblem
        }
        Button {
            objectName: "previewCollage"
            text: qsTr("Vorschau")
            enabled: !editor.collage.previewing
            onClicked: editor.collage.previewSession(editor.rowIndex)
        }
        FieldProblem {
            objectName: "collageProblem"
            Layout.fillWidth: true
            text: editor.answerIsOurs ? editor.collage.problem : ""
        }
        Image {
            objectName: "preview"
            Layout.fillWidth: true
            Layout.preferredHeight: 200
            visible: editor.answerIsOurs && editor.collage.preview !== ""
            source: editor.answerIsOurs ? editor.collage.preview : ""
            // The provider gives the newest preview under a new number, so nothing is kept for an old one.
            cache: false
            sourceSize: Qt.size(800, 800)
            fillMode: Image.PreserveAspectFit
        }
    }
}
