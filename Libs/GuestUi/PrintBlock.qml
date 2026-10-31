// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// The print offer next to the finished photo. Every tap adds a copy, and the
// copies print once nobody adds another for a moment.
Rectangle {
    id: block

    property int copies
    property int maxCopies
    property bool sent
    property int confirmMs

    // Counts down on its own from confirmMs, because the core only says when the timer starts over.
    property int secondsLeft: 0
    readonly property bool counting: copies > 0 && !sent
    readonly property string copiesText: copies === 1 ? qsTr("1 Abzug") : qsTr("%1 Abzüge").arg(copies)

    signal tapped

    function restartTimer() {
        secondsLeft = Math.ceil(confirmMs / 1000);
        if (counting) {
            secondsTimer.restart();
            barAnimation.restart();
        } else {
            secondsTimer.stop();
            barAnimation.stop();
        }
    }

    color: "#202020"
    radius: 24
    implicitWidth: 420
    implicitHeight: content.implicitHeight + 64

    onCopiesChanged: restartTimer()
    onSentChanged: restartTimer()
    Component.onCompleted: restartTimer()

    Timer {
        id: secondsTimer
        interval: 1000
        repeat: true
        onTriggered: block.secondsLeft = Math.max(0, block.secondsLeft - 1)
    }

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - 64
        spacing: 24

        Label {
            text: qsTr("Drucken")
            color: "white"
            font.pixelSize: 56
        }

        Label {
            objectName: "printLabel"
            width: parent.width
            wrapMode: Text.WordWrap
            color: "white"
            font.pixelSize: 32
            text: {
                if (block.sent)
                    return block.copies === 1 ? qsTr("1 Abzug wird gedruckt …") : qsTr("%1 werden gedruckt …").arg(block.copiesText);
                if (block.copies === 0)
                    return qsTr("Tippe hier, um es zu drucken");
                return qsTr("%1 · Tippe für einen weiteren · Druck in %2 s").arg(block.copiesText).arg(block.secondsLeft);
            }
        }

        // Shows how long until the copies print.
        Rectangle {
            id: track
            width: parent.width
            height: 8
            radius: 4
            color: "#404040"
            visible: block.counting

            Rectangle {
                id: fill
                height: parent.height
                radius: parent.radius
                color: "white"
            }

            NumberAnimation {
                id: barAnimation
                target: fill
                property: "width"
                from: track.width
                to: 0
                duration: block.confirmMs
            }
        }
    }

    TapHandler {
        enabled: !block.sent
        onTapped: block.tapped()
    }
}
