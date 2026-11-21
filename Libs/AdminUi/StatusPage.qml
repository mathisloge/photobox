// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// What the guests see, how every device is doing, and the log behind a button.
AdminPage {
    id: page

    // By DeviceHealth: Connecting, Ok, Error.
    readonly property var stateWords: [qsTr("verbindet …"), qsTr("verbunden"), qsTr("Fehler")]

    // The operator knows a storage target, a buzzer or the light by the name given in box.json. The other kinds
    // are one of a kind, and their ids mean nothing to the operator.
    function plainName(kind, name) {
        switch (kind) {
        case 0:
            return qsTr("Kamera");
        case 1:
            return qsTr("Drucker");
        case 2:
            return qsTr("Speicherziel „%1“").arg(name);
        case 3:
            return qsTr("Buzzer „%1“").arg(name);
        case 4:
            return qsTr("Kameralicht „%1“").arg(name);
        case 5:
            return qsTr("Handy-Download");
        case 6:
            return qsTr("Event-Ordner");
        }
        return name;
    }

    title: qsTr("Status")
    group: qsTr("Am Abend")
    // Every device's health shows here, so any device in Error marks the page.
    deviceAlarm: page.admin.status.errorKinds.length > 0
    // The status stays usable while a change runs.
    editing: false

    // The log is a popup of its own, so it must not stay over the guests once the menu closes or leaves this page.
    onVisibleChanged: {
        if (!page.visible) {
            logView.close();
        }
    }

    Label {
        text: qsTr("Das sehen die Gäste gerade")
        font.bold: true
    }

    Label {
        objectName: "noGuestWarning"
        visible: page.admin.guestWarnings.length === 0
        text: qsTr("Die Gäste sehen gerade keine Warnung.")
    }

    Repeater {
        model: page.admin.guestWarnings

        delegate: Item {
            id: warning

            required property var modelData

            objectName: "guestWarning"
            Layout.fillWidth: true
            implicitHeight: warningColumn.implicitHeight + 24
            // The texts are for the guests and the staff, never markup.
            property alias text: warningLabel.text
            property alias hint: hintLabel.text

            StyleReader {
                id: warningStyle
                controlType: StyleKit.style.cardType
            }
            Rectangle {
                anchors.fill: parent
                radius: warningStyle.background.radius
                color: warningStyle.background.color
                border.width: warningStyle.background.border.width
                border.color: warningStyle.background.border.color
            }
            ColumnLayout {
                id: warningColumn
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6

                Label {
                    id: warningLabel
                    Layout.fillWidth: true
                    text: warning.modelData.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                Label {
                    id: hintLabel
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: warning.modelData.hint
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    opacity: 0.8
                }
            }
        }
    }

    Label {
        Layout.topMargin: 12
        text: qsTr("Geräte")
        font.bold: true
    }

    ListView {
        objectName: "statusList"
        Layout.fillWidth: true
        Layout.preferredHeight: contentHeight
        interactive: false
        spacing: 8
        model: page.admin.status

        delegate: Item {
            id: row

            required property string name
            required property int kind
            required property int health
            required property string detail

            width: ListView.view.width
            implicitHeight: rowLayout.implicitHeight + 24
            height: implicitHeight

            StyleReader {
                id: rowStyle
                controlType: StyleKit.style.cardType
            }
            Rectangle {
                anchors.fill: parent
                radius: rowStyle.background.radius
                color: rowStyle.background.color
                border.width: rowStyle.background.border.width
                border.color: row.health === 2 ? StyleKit.style.alarm : rowStyle.background.border.color
            }
            RowLayout {
                id: rowLayout
                anchors.fill: parent
                anchors.margins: 12
                spacing: 12

                // The style sizes the dot. The word beside it says the same, because a colour alone tells a
                // screen reader nothing. An error is the filled red dot, a device still connecting is a ring.
                Rectangle {
                    objectName: "healthDot"
                    implicitWidth: dotStyle.background.width
                    implicitHeight: dotStyle.background.height
                    radius: dotStyle.background.radius
                    color: row.health === 2 ? dotStyle.background.color : row.health === 1 ? StyleKit.style.ink : "transparent"
                    border.width: row.health === 0 ? 2 : 0
                    border.color: StyleKit.style.ink
                    Accessible.ignored: true

                    StyleReader {
                        id: dotStyle
                        controlType: StyleKit.style.dotType
                    }
                }
                // Names come from box.json and the devices, so they are never read as markup.
                // A long name gives way as well, so the row never runs past the page.
                Label {
                    objectName: "rowName"
                    Layout.maximumWidth: row.width / 2
                    text: page.plainName(row.kind, row.name)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.bold: true
                }
                Label {
                    objectName: "rowState"
                    text: page.stateWords[row.health] ?? ""
                    StyleVariation.variations: row.health === 2 ? ["danger"] : []
                }
                Label {
                    objectName: "rowDetail"
                    Layout.fillWidth: true
                    text: row.detail
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    opacity: 0.8
                }
            }
        }
    }

    Button {
        objectName: "showLog"
        Layout.topMargin: 12
        text: qsTr("Protokoll anzeigen")
        onClicked: logView.open()
    }

    LogView {
        id: logView
        objectName: "logView"
        admin: page.admin
    }
}
