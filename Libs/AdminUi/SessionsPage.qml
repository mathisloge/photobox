// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The sessions guests can start, each with its name, colour and print settings.
ColumnLayout {
    id: page

    required property var admin
    // The storyboard's session colours.
    readonly property var swatches: ["#c2185b", "#7b5e57", "#1565c0", "#2e7d32", "#ef6c00", "#6a1b9a"]

    // Reads the list itself, so each field's problem follows every change of it.
    function problem(field) {
        const found = page.admin.problems.find(problem => problem.field === field);
        return found ? found.message : "";
    }

    spacing: 12

    ListView {
        id: list
        objectName: "sessionList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 16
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
            Label {
                visible: text !== ""
                color: "red"
                text: page.problem("sessions[" + row.index + "].name")
            }
            RowLayout {
                ComboBox {
                    model: [qsTr("Kein Druck"), qsTr("Auf Wunsch"), qsTr("Immer")]
                    currentIndex: row.printMode
                    onActivated: index => row.model.printMode = index
                }
                Label {
                    text: qsTr("Höchstens")
                }
                SpinBox {
                    from: 1
                    to: 10
                    value: row.maxCopies
                    onValueModified: row.model.maxCopies = value
                }
                Label {
                    visible: text !== ""
                    color: "red"
                    text: page.problem("sessions[" + row.index + "].max_copies")
                }
                Label {
                    visible: row.isCollage
                    text: qsTr("Collage: %1").arg(row.templateFile)
                }
                Item {
                    Layout.fillWidth: true
                }
                Button {
                    text: qsTr("↑", "move the session up")
                    enabled: row.index > 0
                    onClicked: page.admin.sessions.move(row.index, row.index - 1)
                }
                Button {
                    text: qsTr("↓", "move the session down")
                    enabled: row.index < list.count - 1
                    onClicked: page.admin.sessions.move(row.index, row.index + 1)
                }
                Button {
                    text: qsTr("Entfernen")
                    enabled: list.count > 1
                    onClicked: page.admin.sessions.remove(row.index)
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
