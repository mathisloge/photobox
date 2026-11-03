// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// A white frame with a wider edge at the bottom. What it shows goes inside as a child.
Item {
    id: root

    default property alias content: picture.data
    // From 1 for a whole frame down to 0, where the picture takes the full size.
    property real framed: 1
    property string label
    property string labelFamily
    property color labelColor

    // The frame's parts as shares of the photo's width, for those who fit it to a picture.
    readonly property real edgeShare: 0.06
    readonly property real chinShare: 0.16
    readonly property real edge: width * edgeShare * framed
    readonly property real chin: width * chinShare * framed
    readonly property size pictureSize: Qt.size(picture.width, picture.height)

    PaperSheet {
        id: frame
        anchors.fill: parent
        shadowed: root.framed > 0
    }

    Item {
        id: picture
        anchors.fill: parent
        anchors.margins: root.edge
        anchors.bottomMargin: root.chin
    }

    // Video and pictures have hard edges when tilted, so the frame's smooth edge lies over them.
    Rectangle {
        objectName: "pictureEdge"
        anchors.fill: picture
        anchors.margins: -1
        visible: root.framed > 0
        antialiasing: true
        color: "transparent"
        border.width: 2
        border.color: frame.color
    }

    Text {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.chin
        // Hidden during a move, so its glyphs are not drawn anew every frame.
        visible: root.framed >= 1 && root.label !== ""
        text: root.label
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: root.labelColor
        font.family: root.labelFamily
        font.pixelSize: Math.max(1, root.chin * 0.6)
    }
}
