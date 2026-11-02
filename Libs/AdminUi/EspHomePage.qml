// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The buzzers and the light ring, how to reach each one and how it is doing.
ColumnLayout {
    id: page

    required property var admin
    readonly property var esphome: admin.box.esphome
    readonly property var health: admin.status.peripheralHealth
    readonly property var fieldProblems: admin.fieldProblems
    readonly property var kindNames: [qsTr("Buzzer"), qsTr("Kameralicht")]
    readonly property var healthColors: ["orange", "green", "red"]

    function problem(field) {
        return page.fieldProblems[field] ?? "";
    }

    spacing: 12

    ListView {
        objectName: "deviceList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 16
        model: page.esphome

        delegate: ColumnLayout {
            id: row

            required property int index
            required property var model
            required property string deviceId
            required property int kind
            required property string url
            required property bool saved

            width: ListView.view.width

            RowLayout {
                // Grey until the box was told about the device. The label next to it names the device.
                Rectangle {
                    objectName: "healthDot"
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                    radius: 8
                    color: page.healthColors[page.health[row.deviceId]] ?? "grey"
                    Accessible.ignored: true
                }
                Label {
                    text: page.kindNames[row.kind]
                }
                // Sessions name a device by its id, so a saved one keeps it.
                TextField {
                    objectName: "deviceId"
                    Layout.preferredWidth: 200
                    text: row.deviceId
                    readOnly: row.saved
                    onTextEdited: row.model.deviceId = text
                    // The model refuses an id that is empty or taken, so the field goes back to what it holds.
                    onEditingFinished: text = Qt.binding(() => row.deviceId)
                }
                TextField {
                    objectName: "deviceUrl"
                    Layout.fillWidth: true
                    placeholderText: "http://photobox-trigger-1.local"
                    text: row.url
                    onTextEdited: row.model.url = text
                    // The model refuses an empty address, so the field goes back to what it holds.
                    onEditingFinished: text = Qt.binding(() => row.url)
                }
                Button {
                    objectName: "removeDevice"
                    text: qsTr("Entfernen")
                    onClicked: page.esphome.remove(row.index)
                }
            }
            FieldProblem {
                objectName: "idProblem"
                Layout.fillWidth: true
                text: page.problem("esphome[" + row.index + "].id")
            }
            FieldProblem {
                objectName: "urlProblem"
                Layout.fillWidth: true
                text: page.problem("esphome[" + row.index + "].url")
            }
        }
    }

    RowLayout {
        Button {
            objectName: "addBuzzer"
            text: qsTr("Buzzer hinzufügen")
            onClicked: page.esphome.add(0)
        }
        Button {
            objectName: "addLight"
            text: qsTr("Kameralicht hinzufügen")
            enabled: !page.esphome.hasLight
            onClicked: page.esphome.add(1)
        }
    }
}
