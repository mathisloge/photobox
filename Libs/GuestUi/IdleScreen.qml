// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

Item {
    id: root

    required property var sessions
    property bool acceptsInput: true
    // While the box changes its devices, nothing can start, so the buttons wait and say why.
    property bool paused: false
    property alias videoSink: videoOutput.videoSink

    signal sessionRequested(string sessionId)

    VideoOutput {
        id: videoOutput
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
    }

    Label {
        objectName: "pausedHint"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 120
        // Guests in a session finish it undisturbed. The hint is for those who want to start one.
        visible: root.paused && root.acceptsInput
        text: qsTr("Einen Moment …")
        color: "white"
        font.pixelSize: 40
    }

    RowLayout {
        objectName: "sessionRow"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 32
        spacing: 24
        visible: root.acceptsInput

        Repeater {
            model: root.sessions

            delegate: Button {
                required property string sessionId
                required property string name
                required property color color

                objectName: "sessionButton"
                enabled: !root.paused
                text: name
                palette.button: color
                onClicked: root.sessionRequested(sessionId)
            }
        }
    }
}
