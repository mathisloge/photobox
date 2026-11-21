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

    readonly property var kindNames: [qsTr("Kamera"), qsTr("Drucker"), qsTr("Speicherziel"), qsTr("Buzzer"), qsTr("Kameralicht"), qsTr("Handy-Download"), qsTr("Fotos")]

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
            StyleReader {
                id: dotStyle
                controlType: StyleKit.style.dotType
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

                // The label next to it names the device, and the colour alone tells a screen reader nothing.
                // An error is also the filled red dot, and a device still connecting is a ring.
                Rectangle {
                    Layout.preferredWidth: dotStyle.background.width
                    Layout.preferredHeight: dotStyle.background.height
                    radius: dotStyle.background.radius
                    color: row.health === 2 ? StyleKit.style.alarm : row.health === 1 ? StyleKit.style.ink : "transparent"
                    border.width: row.health === 0 ? 2 : 0
                    border.color: StyleKit.style.ink
                    Accessible.ignored: true
                }
                // Names and details come from box.json and the devices, so they are never read as markup.
                // A long name gives way as well, so the row never runs past the page.
                Label {
                    Layout.maximumWidth: row.width / 2
                    text: qsTr("%1: %2").arg(page.kindNames[row.kind]).arg(row.name)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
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
