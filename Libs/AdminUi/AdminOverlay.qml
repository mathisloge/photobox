// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The admin menu over the whole guest screen. Locked until the PIN is typed.
Popup {
    id: overlay

    required property var admin
    // Set once the admin confirmed that a broken box.json may be replaced.
    property bool replaceBroken: false
    property bool wrongPin: false

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 1280
    height: parent ? parent.height : 720
    modal: true
    closePolicy: Popup.NoAutoClose
    padding: 24

    // Closing locks it again, so the next guest needs the PIN.
    onClosed: {
        overlay.admin.lock();
        overlay.wrongPin = false;
    }
    // The view model locks on its own after a while without a touch, and the menu closes with it.
    Connections {
        target: overlay.admin
        function onUnlockedChanged() {
            if (!overlay.admin.unlocked && overlay.opened)
                overlay.close();
        }
    }

    contentItem: Item {
        ColumnLayout {
            anchors.centerIn: parent
            visible: !overlay.admin.unlocked
            spacing: 16

            PinPad {
                objectName: "pinPad"
                Layout.alignment: Qt.AlignHCenter
                lockedSeconds: overlay.admin.lockedSeconds
                onEntered: pin => overlay.wrongPin = !overlay.admin.unlock(pin)
            }
            Label {
                Layout.alignment: Qt.AlignHCenter
                visible: overlay.wrongPin && overlay.admin.lockedSeconds === 0
                text: qsTr("Falsche PIN")
                color: "red"
            }
            Button {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Zurück")
                onClicked: overlay.close()
            }
        }

        ColumnLayout {
            anchors.fill: parent
            visible: overlay.admin.unlocked
            spacing: 12

            Label {
                objectName: "waitingBanner"
                Layout.fillWidth: true
                visible: overlay.admin.waitingForGuests
                text: qsTr("Wartet, bis die Gäste fertig sind …")
            }
            RowLayout {
                objectName: "brokenBanner"
                visible: overlay.admin.boxBroken
                Label {
                    text: qsTr("box.json konnte nicht gelesen werden")
                    color: "red"
                }
                CheckBox {
                    text: qsTr("Beim nächsten Speichern ersetzen")
                    checked: overlay.replaceBroken
                    onToggled: overlay.replaceBroken = checked
                }
            }
            RowLayout {
                objectName: "pinBanner"
                visible: !overlay.admin.pinSet
                Label {
                    text: qsTr("Bitte eine PIN festlegen")
                }
                TextField {
                    id: newPin
                    placeholderText: qsTr("4 bis 8 Ziffern")
                    inputMethodHints: Qt.ImhDigitsOnly
                    echoMode: TextInput.Password
                    validator: RegularExpressionValidator {
                        regularExpression: /^\d{0,8}$/
                    }
                }
                Button {
                    text: qsTr("PIN festlegen")
                    enabled: newPin.text.length >= 4
                    onClicked: {
                        overlay.admin.setPin(newPin.text, overlay.replaceBroken);
                        newPin.text = "";
                    }
                }
            }
            // Problems that belong to no single field, such as a change that is still running.
            Repeater {
                model: overlay.admin.problems
                delegate: Label {
                    required property var modelData
                    visible: modelData.field === ""
                    // A broken file says which one.
                    text: modelData.file === "" ? modelData.message : modelData.file + ": " + modelData.message
                    color: "red"
                }
            }

            TabBar {
                id: tabs
                Layout.fillWidth: true
                TabButton {
                    text: qsTr("Event")
                }
                TabButton {
                    text: qsTr("Sessions")
                }
                TabButton {
                    text: qsTr("Status")
                }
            }
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: tabs.currentIndex

                EventPage {
                    admin: overlay.admin
                    replaceBroken: overlay.replaceBroken
                }
                SessionsPage {
                    admin: overlay.admin
                }
                StatusPage {
                    admin: overlay.admin
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                BusyIndicator {
                    running: overlay.admin.busy
                    visible: running
                }
                Button {
                    text: qsTr("Übernehmen")
                    enabled: !overlay.admin.busy
                    onClicked: overlay.admin.applyEvent()
                }
                Button {
                    text: qsTr("Verwerfen")
                    enabled: !overlay.admin.busy
                    onClicked: overlay.admin.discard()
                }
                Button {
                    text: qsTr("Schließen")
                    onClicked: overlay.close()
                }
            }
        }

        // Any touch keeps the menu open. It lies above the controls, because they take their presses
        // before a handler below them sees one. A PointHandler only watches, so the presses still reach them.
        Item {
            anchors.fill: parent
            z: 1
            PointHandler {
                onActiveChanged: {
                    if (active)
                        overlay.admin.touch();
                }
            }
        }
    }
}
