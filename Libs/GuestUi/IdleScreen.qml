// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    required property var sessions
    required property var theme
    property list<string> shots
    property string eventName
    property bool anyBuzzer: false
    property bool acceptsInput: true
    // While the box changes its devices, nothing can start, so the buttons wait and say why.
    property bool paused: false
    property bool fullScreen: false
    property alias videoSink: stage.videoSink

    signal sessionRequested(string sessionId)

    readonly property real gap: height * 0.02
    readonly property real buttonHeight: height * 0.085
    readonly property int rowsThatFit: Math.max(1, Math.floor((height * 0.62 + gap) / (buttonHeight + gap)))
    // Many sessions share the rows, so every button stays on the screen.
    readonly property int buttonColumns: Math.max(1, Math.ceil(sessionButtons.count / rowsThatFit))

    PaperBackground {
        anchors.fill: parent
        visible: !stage.covering
        paper: root.theme.paper
    }

    ShotsTable {
        anchors.fill: parent
        visible: !stage.covering
        shots: root.shots
    }

    Column {
        anchors.right: parent.right
        anchors.rightMargin: root.width * 0.06
        y: root.height * 0.1
        width: root.width * 0.3
        spacing: root.gap
        visible: !stage.covering

        Label {
            objectName: "eventTitle"
            width: parent.width
            height: root.height * 0.12
            text: root.eventName
            textFormat: Text.PlainText
            color: root.theme.ink
            font.family: root.theme.titleFamily
            font.pixelSize: root.height * 0.11
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 32
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        Flow {
            id: sessionRow
            objectName: "sessionRow"
            width: parent.width
            spacing: root.gap
            visible: root.acceptsInput

            Repeater {
                id: sessionButtons
                model: root.sessions

                delegate: Button {
                    id: sessionButton

                    required property string sessionId
                    required property string name
                    required property color color

                    objectName: "sessionButton"
                    // Rounded down, so a rounding error cannot push the last button onto another row.
                    width: Math.floor((sessionRow.width - sessionRow.spacing * (root.buttonColumns - 1)) / root.buttonColumns)
                    height: root.buttonHeight
                    enabled: !root.paused
                    text: name
                    onClicked: root.sessionRequested(sessionId)

                    contentItem: Label {
                        text: sessionButton.text
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        color: "white"
                        font.bold: true
                        font.pixelSize: Math.max(12, root.height * 0.03)
                    }

                    background: Rectangle {
                        radius: height / 2
                        color: Qt.alpha(Qt.darker(sessionButton.color, 1.4), sessionButton.enabled ? 1 : 0.5)

                        Rectangle {
                            anchors.fill: parent
                            anchors.bottomMargin: sessionButton.pressed ? 0 : 3
                            radius: parent.radius
                            color: Qt.alpha(sessionButton.color, sessionButton.enabled ? 1 : 0.5)
                        }
                    }
                }
            }
        }

        Label {
            objectName: "buzzerHint"
            width: parent.width
            visible: root.anyBuzzer && root.acceptsInput && !root.paused
            text: qsTr("oder Buzzer drücken")
            color: root.theme.ink
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 2
            font.pixelSize: root.height * 0.028
        }

        Label {
            objectName: "pausedHint"
            width: parent.width
            // Guests in a session finish it undisturbed. The hint is for those who want to start one.
            visible: root.paused && root.acceptsInput
            text: qsTr("Einen Moment …")
            color: root.theme.ink
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: root.height * 0.04
        }
    }

    LiveStage {
        id: stage
        objectName: "liveStage"
        fullScreen: root.fullScreen
        labelFamily: root.theme.titleFamily
        labelColor: root.theme.ink
    }
}
