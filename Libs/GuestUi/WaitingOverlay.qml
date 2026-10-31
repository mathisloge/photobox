// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// Covers the screen while the camera is gone, so guests know the box has not frozen.
Rectangle {
    property bool active

    visible: active
    color: "#c0000000"

    Label {
        objectName: "waitingLabel"
        anchors.centerIn: parent
        text: qsTr("Einen Moment bitte …")
        color: "white"
        font.pixelSize: 64
    }
}
