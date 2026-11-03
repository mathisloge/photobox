// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// The evening's last shots, scattered around the live view as an attract loop.
Item {
    id: root

    property list<string> shots

    // Fractions of the table, so 720p and 1080p look alike.
    readonly property var spots: [
        { x: 0.44, y: 0.06, width: 0.12, height: 0.30, tilt: -6 },
        { x: 0.50, y: 0.52, width: 0.13, height: 0.34, tilt: 14 },
        { x: 0.51, y: 0.28, width: 0.12, height: 0.30, tilt: -8 },
        { x: 0.01, y: 0.62, width: 0.12, height: 0.30, tilt: 20 },
        { x: 0.02, y: 0.03, width: 0.11, height: 0.28, tilt: 30 }
    ]

    Accessible.ignored: true

    Repeater {
        model: root.shots

        delegate: InstantPhoto {
            id: photo

            required property string modelData
            required property int index
            readonly property var spot: root.spots[index % root.spots.length]
            readonly property alias drifting: drift.running

            objectName: "tablePhoto"
            x: root.width * spot.x
            y: root.height * spot.y
            width: root.width * spot.width
            height: root.height * spot.height
            rotation: spot.tilt
            // The provider keeps only so many previews. A shot it lost is simply not on the table,
            // and a shot still loading shows no empty frame.
            visible: shotImage.status === Image.Ready

            Image {
                id: shotImage
                anchors.fill: parent
                source: photo.modelData
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                clip: true
                sourceSize.width: width
                sourceSize.height: height
            }

            SequentialAnimation {
                id: drift
                running: photo.visible
                loops: Animation.Infinite
                RotationAnimator {
                    target: photo
                    from: photo.spot.tilt
                    to: photo.spot.tilt + 1.5
                    duration: 9000 + photo.index * 1100
                    easing.type: Easing.InOutSine
                }
                RotationAnimator {
                    target: photo
                    from: photo.spot.tilt + 1.5
                    to: photo.spot.tilt
                    duration: 9000 + photo.index * 1100
                    easing.type: Easing.InOutSine
                }
            }
        }
    }
}
