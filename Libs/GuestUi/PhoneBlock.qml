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
    // The codes shrink so the block stays within this, for example next to the print block on a small screen.
    property real maxHeight: Infinity

    readonly property bool numbered: wifiSource !== ""
    readonly property int padding: 24

    color: "#202020"
    radius: 24
    implicitWidth: 420
    implicitHeight: content.implicitHeight + 2 * padding

    component QrCell: Column {
        id: cell

        property string number
        property string label
        property alias source: code.source
        // The space the code may take. It is drawn at a whole number of pixels per module, so it stays sharp.
        property real size
        // Fixed apart from the code, so the caption never depends on the code's size.
        property real captionWidth
        readonly property real captionHeight: caption.implicitHeight

        spacing: 8

        Image {
            id: code
            objectName: "codeImage"
            readonly property real shown: implicitWidth > 0 ? Math.max(1, Math.floor(cell.size / implicitWidth)) * implicitWidth : cell.size
            anchors.horizontalCenter: parent.horizontalCenter
            width: shown
            height: shown
            fillMode: Image.PreserveAspectFit
            // The modules must stay sharp squares, or phones cannot read the code.
            smooth: false
        }

        Row {
            id: caption
            width: cell.captionWidth
            spacing: 8

            Label {
                id: numberLabel
                objectName: "codeNumber"
                visible: cell.number !== ""
                text: cell.number
                color: "white"
                font.pixelSize: 28
                font.bold: true
            }

            Label {
                width: caption.width - (numberLabel.visible ? numberLabel.width + caption.spacing : 0)
                wrapMode: Text.WordWrap
                text: cell.label
                color: "white"
                font.pixelSize: 24
            }
        }
    }

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - 2 * block.padding
        spacing: 12

        Label {
            id: heading
            text: qsTr("Auf dein Handy")
            color: "white"
            font.pixelSize: 32
        }

        Row {
            id: codes

            readonly property real widthSize: block.numbered ? (content.width - spacing) / 2 : Math.min(content.width, 240)
            // The taller caption sets the row's height, whichever cell it belongs to.
            readonly property real captionHeight: Math.max(wifiCell.visible ? wifiCell.captionHeight : 0, downloadCell.captionHeight)
            readonly property real heightSize: block.maxHeight - 2 * block.padding - heading.implicitHeight - urlLabel.implicitHeight - 2 * content.spacing - captionHeight - downloadCell.spacing
            readonly property real codeSize: Math.max(0, Math.min(widthSize, heightSize))

            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 24

            QrCell {
                id: wifiCell
                objectName: "wifiCode"
                visible: block.numbered
                number: "1"
                label: qsTr("WLAN verbinden")
                source: block.wifiSource
                size: codes.codeSize
                captionWidth: codes.widthSize
            }

            QrCell {
                id: downloadCell
                objectName: "downloadCode"
                number: block.numbered ? "2" : ""
                label: qsTr("Fotos öffnen")
                source: block.downloadSource
                size: codes.codeSize
                captionWidth: codes.widthSize
            }
        }

        // For phones that cannot scan, the link to type in.
        Label {
            id: urlLabel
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
