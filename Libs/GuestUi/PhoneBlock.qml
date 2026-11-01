// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// The codes that take the finished photo home: one joins the Wi-Fi, one opens
// the session's page. Without Wi-Fi only the page's code shows, without a number.
Rectangle {
    id: block

    property string wifiSource
    property string downloadSource
    property string downloadUrl

    readonly property bool numbered: wifiSource !== ""

    color: "#202020"
    radius: 24
    implicitWidth: 420
    implicitHeight: content.implicitHeight + 64

    component QrCell: Column {
        id: cell

        property string number
        property string label
        property alias source: code.source
        property real size

        spacing: 8

        Label {
            objectName: "codeNumber"
            visible: cell.number !== ""
            text: cell.number
            color: "white"
            font.pixelSize: 32
            font.bold: true
        }

        Image {
            id: code
            objectName: "codeImage"
            width: cell.size
            height: cell.size
            fillMode: Image.PreserveAspectFit
            // The modules must stay sharp squares, or phones cannot read the code.
            smooth: false
        }

        Label {
            width: cell.size
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: cell.label
            color: "white"
            font.pixelSize: 24
        }
    }

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - 64
        spacing: 16

        Label {
            text: qsTr("Auf dein Handy")
            color: "white"
            font.pixelSize: 40
        }

        Row {
            id: codes

            readonly property real codeSize: block.numbered ? (content.width - spacing) / 2 : Math.min(content.width, 240)

            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 24

            QrCell {
                objectName: "wifiCode"
                visible: block.numbered
                number: "1"
                label: qsTr("WLAN verbinden")
                source: block.wifiSource
                size: codes.codeSize
            }

            QrCell {
                objectName: "downloadCode"
                number: block.numbered ? "2" : ""
                label: qsTr("Fotos öffnen")
                source: block.downloadSource
                size: codes.codeSize
            }
        }

        // For phones that cannot scan, the link to type in.
        Label {
            objectName: "downloadUrl"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WrapAnywhere
            text: block.downloadUrl
            color: "#c0c0c0"
            font.pixelSize: 16
        }
    }
}
