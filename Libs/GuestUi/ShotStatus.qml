// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// Tells guests where they are in a session with several photos and what to do next.
Column {
    property int shot
    property int shots
    property bool waiting

    spacing: 16

    Label {
        objectName: "counterLabel"
        anchors.horizontalCenter: parent.horizontalCenter
        visible: parent.shots > 1
        text: qsTr("Foto %1 von %2").arg(parent.shot).arg(parent.shots)
        color: "white"
        font.pixelSize: 40
    }

    Label {
        objectName: "promptLabel"
        anchors.horizontalCenter: parent.horizontalCenter
        visible: parent.waiting
        text: qsTr("Tippe oder drücke für das nächste Foto")
        color: "white"
        font.pixelSize: 48
    }
}
