// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtMultimedia

// The one live view. It lies on the paper as a photo and grows to fill the screen for a session.
InstantPhoto {
    id: root

    property alias videoSink: video.videoSink
    property bool fullScreen: false
    // Once it fills the screen, nothing behind it needs drawing.
    readonly property bool covering: fullScreen && !grow.running

    readonly property real spaceWidth: parent ? parent.width : 0
    readonly property real spaceHeight: parent ? parent.height : 0

    x: spaceWidth * 0.06
    y: spaceHeight * 0.12
    width: spaceWidth * 0.44
    height: spaceHeight * 0.76
    rotation: -2.5
    label: qsTr("Das bist du!")

    // Without a camera the picture stays dark instead of showing the frame through it.
    Rectangle {
        anchors.fill: parent
        antialiasing: true
        color: "black"
    }

    VideoOutput {
        id: video
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
    }

    states: State {
        name: "fullScreen"
        when: root.fullScreen
        PropertyChanges {
            root.x: 0
            root.y: 0
            root.width: root.spaceWidth
            root.height: root.spaceHeight
            root.rotation: 0
            root.framed: 0
        }
    }

    transitions: Transition {
        id: grow
        from: ""
        to: "fullScreen"
        reversible: true
        // The core may move on during the move. This one then stops where it is and the new state takes over.
        NumberAnimation {
            properties: "x,y,width,height,rotation,framed"
            duration: 500
            easing.type: Easing.InOutCubic
            alwaysRunToEnd: false
        }
    }
}
