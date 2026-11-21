// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The Wi-Fi guests join, and the address their phones open the photos at.
AdminPage {
    id: page

    readonly property var box: page.admin.box

    title: qsTr("WLAN & Download")
    group: qsTr("Vorbereitung")
    section: page.box.networkSection
    deviceKinds: [5]
    claims: ["wifi", "phone_download"]
    // Cables and networks change while the box runs, so the list is read whenever the page shows.
    onVisibleChanged: {
        if (visible)
            page.box.refreshAddresses();
    }

    RowLayout {
        spacing: 16

        FieldLabel {
            objectName: "wifiLabel"
            text: qsTr("WLAN-Code zeigen")
            changed: page.isChanged("wifi")
        }
        Switch {
            objectName: "wifiEnabled"
            checked: page.box.wifiEnabled
            onToggled: page.box.wifiEnabled = checked
            Accessible.name: qsTr("WLAN-Code zeigen")
        }
    }
    ColumnLayout {
        objectName: "wifiFields"
        Layout.fillWidth: true
        visible: page.box.wifiEnabled
        spacing: 8

        FieldLabel {
            text: qsTr("Name des WLANs")
            changed: page.isChanged("wifi.ssid")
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
        FieldLabel {
            text: qsTr("Passwort, leer für ein offenes WLAN")
            changed: page.isChanged("wifi.password")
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

    RowLayout {
        spacing: 16

        FieldLabel {
            objectName: "downloadLabel"
            text: qsTr("Download-Code zeigen")
            changed: page.isChanged("phone_download")
        }
        Switch {
            objectName: "downloadEnabled"
            checked: page.box.downloadEnabled
            onToggled: page.box.downloadEnabled = checked
            Accessible.name: qsTr("Download-Code zeigen")
        }
    }
    ColumnLayout {
        objectName: "downloadFields"
        Layout.fillWidth: true
        visible: page.box.downloadEnabled
        spacing: 8

        FieldLabel {
            text: qsTr("Adresse, die die Handys öffnen")
            changed: page.isChanged("phone_download.address")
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
        FieldLabel {
            text: qsTr("Port, auf dem die Box lauscht")
            changed: page.isChanged("phone_download.port")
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
