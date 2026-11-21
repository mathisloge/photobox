// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit

// The menu's pages, grouped by when the admin needs them. It asks each page whether a device of it is in Error
// or one of its fields has a problem, so it knows no devices and no fields itself.
Flickable {
    id: rail

    required property list<Item> pages
    property int current: 0

    signal chosen(int index)

    implicitWidth: 240
    contentWidth: width
    contentHeight: column.implicitHeight
    // It only moves when the entries do not fit, such as under both banners.
    interactive: contentHeight > height
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    Column {
        id: column
        width: rail.width
        topPadding: 8
        bottomPadding: 8
        spacing: 0

        Repeater {
            model: rail.pages

            delegate: Column {
                id: entry

                required property var modelData
                required property int index
                readonly property var page: entry.modelData
                readonly property bool startsGroup: entry.index === 0 || rail.pages[entry.index - 1].group !== entry.page.group

                width: column.width

                Label {
                    objectName: "railGroup"
                    visible: entry.startsGroup
                    width: entry.width
                    height: 28
                    leftPadding: 12
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: 16
                    opacity: 0.7
                    text: entry.page.group
                }
                ItemDelegate {
                    id: delegate

                    objectName: "rail-" + entry.page.objectName
                    width: entry.width
                    height: 52
                    // The dot and the mark sit at the right, so a long title never runs under them.
                    rightPadding: 40
                    // A delegate reads "&" as a shortcut mark, and the title is meant as written.
                    text: entry.page.title.replace(/&/g, "&&")
                    checked: rail.current === entry.index
                    onClicked: rail.chosen(entry.index)

                    // The style gives it the alarm red, so the rail holds no colour of its own.
                    Rectangle {
                        objectName: "alarmDot"
                        anchors.right: parent.right
                        anchors.rightMargin: 22
                        anchors.verticalCenter: parent.verticalCenter
                        visible: entry.page.deviceAlarm
                        width: dotStyle.background.width
                        height: dotStyle.background.height
                        radius: dotStyle.background.radius
                        color: dotStyle.background.color
                        Accessible.role: Accessible.Indicator
                        Accessible.name: qsTr("Ein Gerät hat einen Fehler")

                        StyleReader {
                            id: dotStyle
                            controlType: StyleKit.style.dotType
                        }
                    }
                    // A shape apart from the dot, so a field's problem never reads as a device's.
                    Label {
                        objectName: "problemMark"
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        visible: entry.page.fieldAlarm
                        text: "!"
                        font.bold: true
                        StyleVariation.variations: ["danger"]
                        Accessible.name: qsTr("Eine Einstellung hat ein Problem")
                    }
                }
            }
        }
    }
}
