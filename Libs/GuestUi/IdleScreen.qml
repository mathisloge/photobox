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
    property alias videoSink: videoOutput.videoSink

    signal sessionRequested(string sessionId)

    VideoOutput {
        id: videoOutput
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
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
                text: name
                palette.button: color
                onClicked: root.sessionRequested(sessionId)
            }
        }
    }
}
