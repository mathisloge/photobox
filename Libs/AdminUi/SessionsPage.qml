// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The sessions guests can start, each with its name, colour and print settings.
ColumnLayout {
    id: page

    required property var admin
    // The storyboard's session colours.
    readonly property var swatches: ["#c2185b", "#7b5e57", "#1565c0", "#2e7d32", "#ef6c00", "#6a1b9a"]

    // Read once per change, then each row looks its own problems up.
    readonly property var fieldProblems: admin.fieldProblems

    function problem(field) {
        return page.fieldProblems[field] ?? "";
    }

    spacing: 12

    ListView {
        id: list
        objectName: "sessionList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 16
        // Each row stays alive while it scrolls, because a template it asked to copy may still be on its way.
        cacheBuffer: 100000
        // A collage's row is taller than a small screen, so the page says there is more below.
        ScrollBar.vertical: ScrollBar {}
        model: page.admin.sessions

        delegate: ColumnLayout {
            id: row

            required property int index
            required property var model
            required property string sessionId
            required property string name
            required property color color
            required property int printMode
            required property int maxCopies
            required property bool isCollage
            required property string templateFile

            width: ListView.view.width

            RowLayout {
                TextField {
                    objectName: "sessionName"
                    Layout.fillWidth: true
                    text: row.name
                    onTextEdited: row.model.name = text
                }
                Repeater {
                    model: page.swatches
                    // Big enough for a finger, and the chosen one has a ring that shows on every colour.
                    delegate: Rectangle {
                        id: swatch

                        required property string modelData
                        readonly property bool chosen: Qt.colorEqual(row.color, modelData)

                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        radius: 24
                        color: modelData
                        border.width: chosen ? 6 : 0
                        border.color: "white"
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: qsTr("Farbe %1").arg(modelData)
                        Accessible.checked: chosen
                        TapHandler {
                            onTapped: row.model.color = swatch.modelData
                        }
                    }
                }
            }
            FieldProblem {
                Layout.fillWidth: true
                text: page.problem("sessions[" + row.index + "].name")
            }
            RowLayout {
                ComboBox {
                    Layout.preferredWidth: 200
                    model: [qsTr("Kein Druck"), qsTr("Auf Wunsch"), qsTr("Immer")]
                    currentIndex: row.printMode
                    onActivated: index => row.model.printMode = index
                }
                Label {
                    text: qsTr("Höchstens")
                }
                SpinBox {
                    Layout.preferredWidth: 180
                    from: 1
                    to: 10
                    value: row.maxCopies
                    onValueModified: row.model.maxCopies = value
                }
                // It takes the free room and gives way first, so the buttons after it always stay on the page.
                Label {
                    Layout.fillWidth: true
                    text: row.isCollage ? qsTr("Collage: %1").arg(row.templateFile) : ""
                    elide: Text.ElideMiddle
                    textFormat: Text.PlainText
                }
                Button {
                    objectName: "moveUp"
                    Layout.preferredWidth: 56
                    text: qsTr("↑", "move the session up")
                    enabled: row.index > 0
                    onClicked: page.admin.sessions.move(row.index, row.index - 1)
                }
                Button {
                    objectName: "moveDown"
                    Layout.preferredWidth: 56
                    text: qsTr("↓", "move the session down")
                    enabled: row.index < list.count - 1
                    onClicked: page.admin.sessions.move(row.index, row.index + 1)
                }
                Button {
                    objectName: "removeSession"
                    text: qsTr("Entfernen")
                    enabled: list.count > 1
                    onClicked: page.admin.sessions.remove(row.index)
                }
            }
            CollageEditor {
                objectName: "collageEditor"
                Layout.fillWidth: true
                admin: page.admin
                session: row.model
                rowIndex: row.index
                templateProblem: page.problem("sessions[" + row.index + "].collage.template_file")
                slotsProblem: page.problem("sessions[" + row.index + "].collage.slots")
            }
            FieldProblem {
                objectName: "copiesProblem"
                Layout.fillWidth: true
                text: page.problem("sessions[" + row.index + "].max_copies")
            }
            BuzzerPicks {
                objectName: "buzzerPicks"
                Layout.fillWidth: true
                session: row.model
                buzzerIds: page.admin.box.buzzerIds
            }
            // A problem points at a trigger by its place in the session's list.
            Repeater {
                model: row.model?.triggers ?? []
                delegate: FieldProblem {
                    required property int index

                    objectName: "triggerProblem"
                    Layout.fillWidth: true
                    text: page.problem("sessions[" + row.index + "].triggers[" + index + "]")
                }
            }
        }
    }

    Button {
        objectName: "addSession"
        text: qsTr("Session hinzufügen")
        onClicked: page.admin.sessions.add()
    }
}
