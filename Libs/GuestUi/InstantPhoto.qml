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

    readonly property real edge: width * 0.06 * framed
    readonly property real chin: width * 0.16 * framed

    Rectangle {
        y: root.height * 0.012
        width: root.width
        height: root.height
        visible: root.framed > 0
        antialiasing: true
        color: "#333a2216"
    }

    Rectangle {
        anchors.fill: parent
        antialiasing: true
        color: "#fffdf8"
    }

    Item {
        id: picture
        anchors.fill: parent
        anchors.margins: root.edge
        anchors.bottomMargin: root.chin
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
