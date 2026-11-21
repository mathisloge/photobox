// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// Tells guests where they are in a session with several photos and what to do next.
Item {
    id: root

    required property var theme
    property int shot
    property int shots
    property bool waiting
    // Space at the bottom edge that something else uses.
    property real reservedBottom: 0

    Label {
        objectName: "counterLabel"
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.leftMargin: root.width * 0.04
        anchors.topMargin: root.height * 0.06
        padding: root.height * 0.015
        leftPadding: padding * 2
        rightPadding: padding * 2
        visible: root.shots > 1
        text: qsTr("Bild %1 / %2").arg(root.shot).arg(root.shots)
        color: root.theme.ink
        font.pixelSize: root.height * 0.035
        font.letterSpacing: 2
        background: Rectangle {
            radius: height / 2
            color: Qt.alpha(root.theme.paper, 0.8)
        }
    }

    Label {
        objectName: "promptLabel"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.height * 0.07 + root.reservedBottom
        width: Math.min(implicitWidth, root.width * 0.75)
        elide: Text.ElideRight
        padding: root.height * 0.02
        leftPadding: padding * 2
        rightPadding: padding * 2
        visible: root.waiting
        text: qsTr("Tippe oder drücke für das nächste Foto")
        color: root.theme.ink
        font.pixelSize: root.height * 0.05
        background: Rectangle {
            radius: height / 2
            color: Qt.alpha(root.theme.paper, 0.8)
        }
    }
}
