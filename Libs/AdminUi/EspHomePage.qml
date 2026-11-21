// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The buzzers and the light ring, how to reach each one and how it is doing.
AdminPage {
    id: page

    readonly property var esphome: page.admin.box.esphome
    readonly property var health: page.admin.status.peripheralHealth
    readonly property var kindNames: [qsTr("Buzzer"), qsTr("Kameralicht")]
    readonly property var healthColors: ["orange", "green", "red"]

    title: qsTr("Buzzer & Licht")
    group: qsTr("Am Abend")
    section: page.admin.box.buzzerSection
    // The buzzers and the light ring.
    deviceKinds: [3, 4]
    claims: ["esphome"]
    scrolls: false
    // The question lies on the window's overlay, so it would stay open over the guests once the menu closes.
    onVisibleChanged: {
        if (!visible)
            confirmRemove.close();
    }

    // A buzzer that sessions pick asks first. They keep the pick and show it as missing.
    function removeDevice(row, deviceId) {
        const users = page.admin.sessions.sessionsUsing(deviceId);
        if (users.length === 0) {
            page.esphome.remove(row);
            return;
        }
        confirmRemove.row = row;
        confirmRemove.users = users;
        confirmRemove.open();
    }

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
                ColumnLayout {
                    Layout.preferredWidth: 200
                    FieldLabel {
                        objectName: "idLabel"
                        text: qsTr("Name")
                        changed: page.isChanged("esphome[" + row.index + "].id")
                    }
                    TextField {
                        objectName: "deviceId"
                        Layout.fillWidth: true
                        text: row.deviceId
                        readOnly: row.saved
                        onTextEdited: row.model.deviceId = text
                        // The model refuses an id that is empty or taken, so the field goes back to what it holds.
                        onEditingFinished: text = Qt.binding(() => row.deviceId)
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    FieldLabel {
                        objectName: "urlLabel"
                        text: qsTr("Adresse")
                        changed: page.isChanged("esphome[" + row.index + "].url")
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
                }
                Button {
                    objectName: "removeDevice"
                    Layout.alignment: Qt.AlignBottom
                    text: qsTr("Entfernen")
                    StyleVariation.variations: ["danger"]
                    onClicked: page.removeDevice(row.index, row.deviceId)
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

    RemoveBuzzerDialog {
        id: confirmRemove
        objectName: "removeBuzzerDialog"

        // The row to remove once the admin agrees.
        property int row: -1

        onConfirmed: page.esphome.remove(confirmRemove.row)
    }
}
