// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// The session's shots so far. The newest shows big for a moment, then drops onto the stack in the corner.
Item {
    id: root

    property list<string> shots
    property string big

    readonly property bool inTheAir: big !== "" || landing.running
    readonly property var tilts: [-8, 5, -3, 7]

    readonly property real stackX: width * 0.8
    readonly property real stackY: height * 0.6
    readonly property real stackWidth: width * 0.15
    readonly property real stackHeight: height * 0.32

    // Each shot keeps its own tilt while newer ones land on it.
    function tiltOf(shot: string): real {
        return tilts[Math.max(0, shots.indexOf(shot)) % tilts.length];
    }

    Accessible.ignored: true

    // Every shot has its photo from the start, so it has loaded by the time it lands.
    Repeater {
        model: root.shots

        delegate: ShotPhoto {
            required property string modelData
            required property int index

            objectName: "stackPhoto"
            source: modelData
            // More than four would only hide each other, and the photo in the air has not landed yet.
            visible: loaded && index >= root.shots.length - 4 && !(root.inTheAir && modelData === newest.source)
            x: root.stackX
            y: root.stackY
            width: root.stackWidth
            height: root.stackHeight
            rotation: root.tiltOf(modelData)
        }
    }

    ShotPhoto {
        id: newest
        objectName: "bigPhoto"
        x: root.stackX
        y: root.stackY
        width: root.stackWidth
        height: root.stackHeight
        rotation: root.tiltOf(source)
        visible: root.inTheAir && loaded
        decodeWidth: root.width * 0.6
        decodeHeight: root.height * 0.88

        // It keeps its picture for the flight, after the big one is gone.
        Binding on source {
            when: root.big !== ""
            value: root.big
            restoreMode: Binding.RestoreNone
        }

        states: State {
            name: "big"
            when: root.big !== ""
            PropertyChanges {
                newest.x: root.width * 0.2
                newest.y: root.height * 0.06
                newest.width: root.width * 0.6
                newest.height: root.height * 0.88
                newest.rotation: -1
            }
        }

        transitions: Transition {
            id: landing
            from: "big"
            to: ""
            NumberAnimation {
                properties: "x,y,width,height,rotation"
                duration: 450
                easing.type: Easing.InOutCubic
            }
        }
    }
}
