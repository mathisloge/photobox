// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// One session in the list: what guests see of it, what is wrong with it, and its place among the others.
// A tap on it opens the session's own page. The buttons sit beside the part that opens, not in it, so each
// keeps its own look.
Item {
    id: card

    required property int index
    required property string sessionId
    required property string name
    required property color color
    // 0 off, 1 on request, 2 always.
    required property int printMode
    required property bool isCollage
    required property var triggers
    // The buzzers the box has. A pick that is not among them is missing.
    property list<string> buzzerIds: []
    // Whether a problem names a field of this session.
    property bool hasProblem: false
    property bool isLast: false
    property bool removable: true
    readonly property var missingBuzzers: Array.from(card.triggers ?? []).filter(trigger => !card.buzzerIds.includes(trigger))

    signal openAsked
    signal moveUpAsked
    signal moveDownAsked
    signal removeAsked

    implicitHeight: row.implicitHeight + 16

    // The style gives the card its sheet and line, so the card holds no colour of its own.
    StyleReader {
        id: cardStyle
        controlType: StyleKit.style.cardType
        pressed: opener.down
    }

    Rectangle {
        anchors.fill: parent
        radius: cardStyle.background.radius
        color: cardStyle.background.color
        border.width: cardStyle.background.border.width
        border.color: cardStyle.background.border.color
    }

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 8
        spacing: 12

        ItemDelegate {
            id: opener
            objectName: "openSession"
            Layout.fillWidth: true
            Layout.fillHeight: true
            // The name is the guests', and a delegate would read "&" as a shortcut mark.
            Accessible.name: card.name
            onClicked: card.openAsked()

            contentItem: RowLayout {
                spacing: 16

                // The session's colour on the guests' start screen.
                Rectangle {
                    objectName: "colourDot"
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    radius: 16
                    color: card.color
                    border.width: 1
                    border.color: cardStyle.background.border.color
                    Accessible.ignored: true
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Label {
                        objectName: "cardName"
                        Layout.fillWidth: true
                        text: card.name
                        font.bold: true
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 16

                        Label {
                            objectName: "printMode"
                            text: [qsTr("Kein Druck"), qsTr("Auf Wunsch"), qsTr("Immer")][card.printMode] ?? ""
                            opacity: 0.7
                        }
                        Label {
                            objectName: "collageTag"
                            visible: card.isCollage
                            text: qsTr("Collage")
                            opacity: 0.7
                        }
                        Repeater {
                            model: card.missingBuzzers
                            delegate: Label {
                                required property string modelData
                                objectName: "missingBuzzer"
                                text: qsTr("Buzzer „%1“ fehlt").arg(modelData)
                                textFormat: Text.PlainText
                                StyleVariation.variations: ["danger"]
                            }
                        }
                    }
                }
                // A shape apart from the colour dot, as in the rail, so a problem never reads as a colour.
                Label {
                    objectName: "problemMark"
                    visible: card.hasProblem
                    text: "!"
                    font.bold: true
                    StyleVariation.variations: ["danger"]
                    Accessible.name: qsTr("Eine Einstellung hat ein Problem")
                }
            }
        }
        Button {
            objectName: "moveUp"
            Layout.preferredWidth: 56
            text: qsTr("↑", "move the session up")
            Accessible.name: qsTr("Nach oben")
            enabled: card.index > 0
            onClicked: card.moveUpAsked()
        }
        Button {
            objectName: "moveDown"
            Layout.preferredWidth: 56
            text: qsTr("↓", "move the session down")
            Accessible.name: qsTr("Nach unten")
            enabled: !card.isLast
            onClicked: card.moveDownAsked()
        }
        Button {
            objectName: "removeSession"
            text: qsTr("Entfernen")
            enabled: card.removable
            StyleVariation.variations: ["danger"]
            onClicked: card.removeAsked()
        }
    }
}
