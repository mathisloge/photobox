// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The finished result like a fresh print on paper, with what guests can do with it beside it.
Item {
    id: root

    required property var guest
    required property var theme
    // Space at the bottom edge that something else uses.
    property real reservedBottom: 0

    readonly property real unit: height / 720
    readonly property bool printing: guest.printOffered
    readonly property bool phone: guest.phoneOffered
    readonly property bool anyBlock: printing || phone
    readonly property real margin: 24 * unit
    readonly property real sheetEdge: 16 * unit

    PaperBackground {
        anchors.fill: parent
        paper: root.theme.paper
    }

    PaperSheet {
        objectName: "resultSheet"
        anchors.centerIn: result
        width: result.paintedWidth + 2 * root.sheetEdge
        height: result.paintedHeight + 2 * root.sheetEdge
        rotation: result.rotation
        // A result that is gone leaves no empty sheet behind.
        visible: result.status === Image.Ready
    }

    PreviewScreen {
        id: result
        objectName: "resultPicture"
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: root.margin + root.sheetEdge
        // The note beneath it stays readable.
        anchors.bottomMargin: anchors.margins + note.height
        // The blocks take the right part while either of them shows.
        width: (root.anyBlock ? root.width * 0.6 : root.width) - 2 * anchors.margins
        rotation: -1.5
        antialiasing: true
        // Decoded for the whole screen, so a block that comes or goes does not load the picture anew.
        sourceSize.width: root.width
        sourceSize.height: root.height
        source: root.visible ? root.guest.previewSource : ""
    }

    ShotsOverResult {
        objectName: "shotsOverResult"
        anchors.centerIn: result
        width: result.paintedWidth
        height: result.paintedHeight
        rotation: result.rotation
        visible: result.status === Image.Ready
        roomWidth: result.width
        roomHeight: result.height
        active: root.guest.slotBoxes.length > 0
        shots: root.guest.stackedShots
    }

    Column {
        id: blocks
        anchors.right: parent.right
        anchors.rightMargin: root.margin
        anchors.top: parent.top
        anchors.topMargin: root.margin
        width: root.width * 0.4 - 2 * root.margin
        spacing: root.margin

        PrintBlock {
            id: printBlock
            objectName: "printBlock"
            width: parent.width
            theme: root.theme
            unit: root.unit
            visible: root.printing
            buzzer: root.guest.sessionBuzzer
            copies: root.guest.copies
            maxCopies: root.guest.maxCopies
            sent: root.guest.printSent
            confirmMs: root.guest.printConfirmMs
            onTapped: root.guest.press()
        }

        PhoneBlock {
            objectName: "phoneBlock"
            width: parent.width
            theme: root.theme
            unit: root.unit
            // Both blocks must fit the screen, so the codes take what the rest leaves.
            maxHeight: note.y - blocks.y - root.margin - (printBlock.visible ? printBlock.height + blocks.spacing : 0)
            visible: root.phone
            wifiSource: root.guest.wifiQrSource
            downloadSource: root.guest.downloadQrSource
            downloadUrl: root.guest.downloadUrl
        }
    }

    NextRoundNote {
        id: note
        objectName: "nextRoundNote"
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: root.margin
        anchors.bottomMargin: root.margin + root.reservedBottom
        theme: root.theme
        unit: root.unit
        ms: root.guest.nextRoundMs
        revision: root.guest.nextRoundRevision
    }
}
