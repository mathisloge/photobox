// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The Wi-Fi guests join, and the address their phones open the photos at.
ScrollView {
    id: page

    required property var admin
    readonly property var box: admin.box
    // Read once per change, then each field looks its own problem up.
    readonly property var fieldProblems: admin.fieldProblems

    function problem(field) {
        return page.fieldProblems[field] ?? "";
    }

    // A page takes the width it is given. Its implicit width would loop with the scroll bar's room.
    implicitWidth: 0
    contentWidth: availableWidth
    // Cables and networks change while the box runs, so the list is read whenever the page shows.
    onVisibleChanged: {
        if (visible)
            page.box.refreshAddresses();
    }

    ColumnLayout {
        width: page.availableWidth
        spacing: 12

        Switch {
            objectName: "wifiEnabled"
            text: qsTr("WLAN-Code zeigen")
            checked: page.box.wifiEnabled
            onToggled: page.box.wifiEnabled = checked
        }
        ColumnLayout {
            objectName: "wifiFields"
            Layout.fillWidth: true
            visible: page.box.wifiEnabled
            spacing: 8

            Label {
                text: qsTr("Name des WLANs")
            }
            TextField {
                objectName: "wifiSsid"
                Layout.fillWidth: true
                text: page.box.wifiSsid
                onTextEdited: page.box.wifiSsid = text
            }
            FieldProblem {
                Layout.fillWidth: true
                text: page.problem("wifi.ssid")
            }
            Label {
                text: qsTr("Passwort, leer für ein offenes WLAN")
            }
            // Guests see it in the join code anyway, so it is shown as typed.
            TextField {
                objectName: "wifiPassword"
                Layout.fillWidth: true
                text: page.box.wifiPassword
                onTextEdited: page.box.wifiPassword = text
            }
            FieldProblem {
                Layout.fillWidth: true
                text: page.problem("wifi.password")
            }
        }

        MenuSeparator {
            Layout.fillWidth: true
        }

        Switch {
            objectName: "downloadEnabled"
            text: qsTr("Download-Code zeigen")
            checked: page.box.downloadEnabled
            onToggled: page.box.downloadEnabled = checked
        }
        ColumnLayout {
            objectName: "downloadFields"
            Layout.fillWidth: true
            visible: page.box.downloadEnabled
            spacing: 8

            Label {
                text: qsTr("Adresse, die die Handys öffnen")
            }
            TextField {
                objectName: "downloadAddress"
                Layout.fillWidth: true
                placeholderText: "http://192.168.4.1:8080"
                text: page.box.downloadAddress
                onTextEdited: page.box.downloadAddress = text
            }
            FieldProblem {
                Layout.fillWidth: true
                text: page.problem("phone_download.address")
            }
            Label {
                text: qsTr("Adressen dieser Box")
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: page.box.addresses
                    delegate: Button {
                        required property var modelData
                        objectName: "address"
                        text: qsTr("%1 (%2)", "an IP address and its network interface").arg(modelData.ipv4).arg(modelData.interface)
                        onClicked: page.box.useAddress(modelData.ipv4)
                    }
                }
            }
            Label {
                objectName: "noAddresses"
                Layout.fillWidth: true
                visible: page.box.addresses.length === 0
                wrapMode: Text.Wrap
                text: qsTr("Keine Netzwerkadresse gefunden. Die Adresse lässt sich auch eintippen.")
            }
            Label {
                text: qsTr("Port, auf dem die Box lauscht")
            }
            // A port is a number, not an amount, so it shows without the locale's thousands separator.
            SpinBox {
                id: portBox
                objectName: "downloadPort"
                from: 1
                to: 65535
                editable: true
                value: page.box.downloadPort
                textFromValue: value => value.toString()
                // An emptied field gives the lowest port, not a value that is no number.
                valueFromText: text => parseInt(text, 10) || portBox.from
                onValueModified: page.box.downloadPort = value
            }
            FieldProblem {
                Layout.fillWidth: true
                text: page.problem("phone_download.port")
            }
        }
    }
}
