// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// The print offer next to the finished photo. Every tap adds a copy, and the
// copies print once nobody adds another for a moment. Everything has its place
// from the start, so the height never changes and the codes beside it stay put.
NumberedBlock {
    id: block

    property int copies
    property int maxCopies
    property bool sent
    property int confirmMs
    property bool buzzer: false

    // Counts down on its own from confirmMs, because the core only says when the timer starts over.
    property int secondsLeft: 0
    readonly property bool counting: copies > 0 && !sent

    signal tapped

    component Step: Row {
        id: step

        property alias number: stepNumber.text
        property alias numberName: stepNumber.objectName
        property alias text: stepText.text
        property alias textName: stepText.objectName
        property int lines: 1

        width: block.width
        spacing: 10 * block.unit

        StepNumber {
            id: stepNumber
            theme: block.theme
            unit: block.unit
        }

        Label {
            id: stepText
            width: step.width - stepNumber.width - step.spacing
            height: Math.ceil(fontInfo.pixelSize * 1.4) * step.lines
            wrapMode: Text.WordWrap
            maximumLineCount: step.lines
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
            color: block.theme.ink
            font.pixelSize: 17 * block.unit
        }
    }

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

    title: qsTr("Ausdrucken")

    // The view model may hand over the copies before the delay, so either one restarts the timer.
    onCopiesChanged: restartTimer()
    onSentChanged: restartTimer()
    onConfirmMsChanged: restartTimer()
    Component.onCompleted: restartTimer()

    Timer {
        id: secondsTimer
        interval: 1000
        repeat: true
        // The core prints when its own timer ends, so the label never claims less than a second.
        onTriggered: block.secondsLeft = Math.max(1, block.secondsLeft - 1)
    }

    TapHandler {
        enabled: !block.sent
        onTapped: block.tapped()
    }

    Step {
        number: "1"
        numberName: "printFirstStep"
        textName: "printFirstStepText"
        lines: 2
        text: block.buzzer ? qsTr("Buzzer drücken oder tippen – jedes Mal eine Kopie") : qsTr("Hier tippen – jedes Mal eine Kopie")
    }

    Row {
        id: cardsLine

        readonly property real cardWidth: Math.max(0, Math.min(30 * block.unit, (block.width - count.implicitWidth - 2 * spacing) / Math.max(1, block.maxCopies) - cards.spacing))

        spacing: 10 * block.unit

        Row {
            id: cards
            objectName: "copyCards"
            spacing: 6 * block.unit

            Repeater {
                model: block.maxCopies

                delegate: Item {
                    id: card

                    required property int index
                    readonly property bool filled: index < block.copies

                    objectName: "copyCard" + index
                    width: cardsLine.cardWidth
                    height: 40 * block.unit

                    PaperSheet {
                        anchors.fill: parent
                        visible: card.filled
                        rotation: card.index % 2 === 0 ? -5 : 4
                    }

                    Rectangle {
                        anchors.fill: parent
                        visible: !card.filled
                        color: "transparent"
                        border.width: 1
                        border.color: Qt.alpha(block.theme.ink, 0.35)
                    }
                }
            }
        }

        Label {
            id: count
            objectName: "copiesCount"
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("%1 / %2").arg(block.copies).arg(block.maxCopies)
            color: block.theme.ink
            font.bold: true
            font.pixelSize: 18 * block.unit
        }
    }

    Step {
        number: "2"
        numberName: "printSecondStep"
        text: qsTr("Kurz warten – druckt automatisch")
    }

    // Shows how long until the copies print.
    Rectangle {
        id: track
        width: parent.width
        height: 6 * block.unit
        radius: height / 2
        color: Qt.alpha(block.theme.ink, 0.15)

        Rectangle {
            id: fill
            height: parent.height
            radius: parent.radius
            visible: block.counting
            color: block.theme.accent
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

    Label {
        objectName: "printLabel"
        width: parent.width
        height: font.pixelSize * 1.4
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        color: block.theme.ink
        font.pixelSize: 16 * block.unit
        text: {
            if (block.sent)
                return qsTr("%n Kopien werden gedruckt …", "", block.copies);
            if (block.copies === 0)
                return qsTr("Tippe hier, um es zu drucken");
            return qsTr("%n Kopien · Druck in %1 s", "", block.copies).arg(block.secondsLeft);
        }
    }
}
