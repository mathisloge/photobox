// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// On a finished collage the shots come in from outside one by one, each big and whole, so guests can
// look at every one of them. Then the collage shows alone again, and this goes on until the screen changes.
Item {
    id: root

    property list<string> shots
    // Only a collage has single shots to show.
    property bool active: false
    property real roomWidth: width
    property real roomHeight: height
    property int restMs: 3000
    property int flightMs: 400
    property int viewMs: 2500
    property int clearMs: 400

    readonly property alias looping: round.running
    // Hidden, nothing flies or loads.
    readonly property var shown: visible && active ? shots : []
    readonly property real flightShare: flightMs / (flightMs + viewMs)
    readonly property var tilts: [-3, 2, -2, 3]
    // From the left, the top and the bottom, because the blocks lie on the right.
    readonly property var directions: [Qt.point(-1, -0.3), Qt.point(-0.2, -1), Qt.point(-1, 0.6), Qt.point(-0.4, 1)]
    // Far enough to start outside the screen from anywhere on it.
    readonly property real farAway: Window.width + Window.height
    // A block that comes or goes changes the room, and that must not load the photos anew.
    readonly property size decodeSize: Qt.size(Window.width, Window.height)

    // How many shots have had their turn. Each turn starts with the flight.
    property real turns: 0
    // From 0 while the shots lie there to 1 when they have flown off again.
    property real leaving: 0

    // Guests tap the blocks, and the shots must never get in their way.
    enabled: false
    Accessible.ignored: true

    onLoopingChanged: {
        if (!looping) {
            turns = 0;
            leaving = 0;
        }
    }

    Repeater {
        model: root.shown

        delegate: ShotPhoto {
            required property string modelData
            required property int index

            readonly property real flight: Math.max(0, Math.min(1, (root.turns - index) / root.flightShare))
            readonly property real arrived: flight * flight * (3 - 2 * flight)
            readonly property bool landed: flight >= 1
            readonly property point direction: root.directions[index % root.directions.length]
            readonly property real away: 1 - arrived + root.leaving
            // The frame takes the shape of the picture, so nothing of the photo is cut off.
            readonly property real heightPerWidth: (1 - 2 * edgeShare * framed) / pictureAspect + (edgeShare + chinShare) * framed

            objectName: "overResultPhoto"
            source: modelData
            framed: 0.5
            decodeWidth: root.decodeSize.width
            decodeHeight: root.decodeSize.height
            width: Math.min(root.roomWidth, root.roomHeight / heightPerWidth)
            height: width * heightPerWidth
            x: (root.width - width) / 2 + direction.x * root.farAway * away
            y: (root.height - height) / 2 + direction.y * root.farAway * away
            rotation: root.tilts[index % root.tilts.length] * (1 + away)
            visible: loaded && flight > 0
        }
    }

    SequentialAnimation {
        id: round
        running: root.shown.length > 0
        loops: Animation.Infinite

        PropertyAction {
            target: root
            property: "turns"
            value: 0
        }
        PropertyAction {
            target: root
            property: "leaving"
            value: 0
        }
        PauseAnimation {
            duration: root.restMs
        }
        NumberAnimation {
            target: root
            property: "turns"
            to: root.shown.length
            duration: (root.flightMs + root.viewMs) * root.shown.length
        }
        NumberAnimation {
            target: root
            property: "leaving"
            to: 1
            duration: root.clearMs
            easing.type: Easing.InCubic
        }
    }
}
