// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// The codes that take the finished photo home: one joins the Wi-Fi, one opens
// the session's page. Without Wi-Fi only the page's code shows, without a number.
NumberedBlock {
    id: block

    property string wifiSource
    property string downloadSource
    property string downloadUrl
    // The codes shrink so the block stays within this, for example next to the print block on a small screen.
    property real maxHeight: Infinity

    readonly property bool numbered: wifiSource !== ""

    title: qsTr("Aufs Handy")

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

        spacing: 8 * block.unit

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
            spacing: 8 * block.unit

            StepNumber {
                id: numberLabel
                objectName: "codeNumber"
                theme: block.theme
                unit: block.unit
                visible: cell.number !== ""
                text: cell.number
            }

            Label {
                width: caption.width - (numberLabel.visible ? numberLabel.width + caption.spacing : 0)
                height: Math.max(implicitHeight, numberLabel.height)
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.WordWrap
                text: cell.label
                color: block.theme.ink
                font.pixelSize: 15 * block.unit
            }
        }
    }

    Row {
        id: codes

        readonly property real widthSize: block.numbered ? (block.width - spacing) / 2 : Math.min(block.width, 240 * block.unit)
        // The taller caption sets the row's height, whichever cell it belongs to.
        readonly property real captionHeight: Math.max(wifiCell.visible ? wifiCell.captionHeight : 0, downloadCell.captionHeight)
        readonly property real heightSize: block.maxHeight - block.titleHeight - urlLabel.implicitHeight - 2 * block.spacing - captionHeight - downloadCell.spacing
        readonly property real codeSize: Math.max(0, Math.min(widthSize, heightSize))

        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 24 * block.unit

        QrCell {
            id: wifiCell
            objectName: "wifiCode"
            visible: block.numbered
            number: "1"
            label: qsTr("WLAN beitreten")
            source: block.wifiSource
            size: codes.codeSize
            captionWidth: codes.widthSize
        }

        QrCell {
            id: downloadCell
            objectName: "downloadCode"
            number: block.numbered ? "2" : ""
            label: qsTr("Scannen und Foto speichern")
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
        textFormat: Text.PlainText
        text: block.downloadUrl
        color: Qt.alpha(block.theme.ink, 0.7)
        font.pixelSize: 13 * block.unit
    }
}
