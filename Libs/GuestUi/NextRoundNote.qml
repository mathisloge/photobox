// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// Counts down to the next round on its own, because the core only says when the time starts over.
Label {
    id: root

    required property var theme
    property int ms
    property int revision
    property real unit: 1
    property int seconds: 0
    readonly property alias ticking: secondsTimer.running

    function restart() {
        seconds = Math.ceil(ms / 1000);
        if (secondsTimer.running)
            secondsTimer.restart();
    }

    visible: ms > 0
    text: qsTr("Nächste Runde in %n s", "", seconds)
    color: Qt.alpha(theme.ink, 0.7)
    font.pixelSize: 16 * unit

    onRevisionChanged: restart()
    Component.onCompleted: restart()

    Timer {
        id: secondsTimer
        interval: 1000
        repeat: true
        running: root.visible && root.seconds > 0
        onTriggered: root.seconds = Math.max(0, root.seconds - 1)
    }
}
