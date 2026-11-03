// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// The shots fly into their places on a sheet, which covers the time a Pi takes to render the collage.
Item {
    id: root

    required property var theme
    property list<string> shots
    property var slotBoxes: []
    property real aspect: 0
    // Where the stack lies, so the flights start where guests last saw the photos.
    property rect flightStart
    property var startTilts: [0]

    readonly property alias pulsing: pulse.running
    readonly property bool hasSheet: aspect > 0 && slotBoxes.length > 0
    // Hidden, nothing flies or loads, and a shot without a place stays out.
    // Each flight holds its own box, so a box that goes away cannot leave a photo without one.
    readonly property var flights: visible && hasSheet
                                    ? shots.slice(0, slotBoxes.length).map((shot, i) => ({ shot: shot, box: slotBoxes[i] })) : []

    readonly property int flightMs: 400

    PaperBackground {
        anchors.fill: parent
        paper: root.theme.paper
    }

    PaperSheet {
        id: sheet
        objectName: "collageSheet"
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height * 0.08
        width: root.hasSheet ? Math.min(root.width * 0.6, root.height * 0.72 * root.aspect) : 0
        height: root.hasSheet ? width / root.aspect : 0
        visible: root.hasSheet

        Repeater {
            model: root.slotBoxes

            delegate: Rectangle {
                required property var modelData

                objectName: "emptySlot"
                x: sheet.width * modelData.x
                y: sheet.height * modelData.y
                width: sheet.width * modelData.width
                height: sheet.height * modelData.height
                color: Qt.alpha(root.theme.ink, 0.12)
            }
        }
    }

    Repeater {
        model: root.flights

        delegate: ShotPhoto {
            id: photo

            required property var modelData
            required property int index
            readonly property var box: modelData.box
            readonly property real boxWidth: sheet.width * box.width
            readonly property real boxHeight: sheet.height * box.height
            // From the stack at 0 to its place on the sheet at 1.
            property real progress: 0

            objectName: "assemblyPhoto"
            source: modelData.shot
            decodeWidth: boxWidth
            decodeHeight: boxHeight
            framed: 1 - progress
            x: root.flightStart.x + (sheet.x + sheet.width * box.x - root.flightStart.x) * progress
            y: root.flightStart.y + (sheet.y + sheet.height * box.y - root.flightStart.y) * progress
            width: root.flightStart.width + (boxWidth - root.flightStart.width) * progress
            height: root.flightStart.height + (boxHeight - root.flightStart.height) * progress
            rotation: (1 - progress) * root.startTilts[index % root.startTilts.length]

            SequentialAnimation {
                running: true

                PauseAnimation {
                    duration: photo.index * root.flightMs
                }
                NumberAnimation {
                    target: photo
                    property: "progress"
                    to: 1
                    duration: root.flightMs
                    easing.type: Easing.InOutCubic
                }
            }
        }
    }

    Label {
        id: waitingText
        objectName: "assemblyText"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.height * 0.06
        text: qsTr("Eure Collage entsteht …")
        color: root.theme.ink
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 4
        font.pixelSize: root.height * 0.035

        // A Pi may take longer than the flight, so this shows the box is still at work.
        SequentialAnimation {
            id: pulse
            running: root.visible
            loops: Animation.Infinite

            OpacityAnimator {
                target: waitingText
                from: 1
                to: 0.4
                duration: 900
                easing.type: Easing.InOutSine
            }
            OpacityAnimator {
                target: waitingText
                from: 0.4
                to: 1
                duration: 900
                easing.type: Easing.InOutSine
            }
        }
    }
}
