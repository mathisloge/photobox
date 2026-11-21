// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// The events to switch to, and a new one to create. It covers the whole screen, so a long list has its room.
// Both go through the menu's guard, so the open page's unsaved edits are asked about first.
Popup {
    id: popup

    required property var admin
    // The overlay, for guard().
    property var menu: null
    // What the covered page and top bar would show, such as why a switch was refused.
    property var problems: []
    // The new event's fields clear once another event runs, so a refused create keeps what was typed.
    readonly property string runningEvent: popup.admin.currentEvent

    // Two events may share a name, so the date tells them apart.
    function eventLabel(event) {
        return event.date === "" ? event.name : qsTr("%1 (%2)", "event name and date").arg(event.name).arg(event.date);
    }

    function switchTo(id) {
        popup.menu.guard(() => popup.admin.switchEvent(id));
    }

    // The fields are read now, so the event is created as it was typed when the admin tapped.
    function create() {
        const name = newName.text;
        const date = newDate.text;
        popup.menu.guard(() => popup.admin.createEvent(name, date));
    }

    parent: QQC.Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 1280
    height: parent ? parent.height : 720
    modal: true
    closePolicy: Popup.CloseOnEscape
    // It lies on the window's overlay, outside the menu that sets the size.
    font.pixelSize: 20
    // The content brings its own margins, as the menu's pages do.
    padding: 0
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0

    // The switch or the create is done, so the list has served.
    onRunningEventChanged: {
        newName.clear();
        newDate.clear();
        popup.close();
    }
    // The next person must not find what the last one typed.
    Connections {
        target: popup.admin
        function onUnlockedChanged() {
            if (!popup.admin.unlocked) {
                newName.clear();
                newDate.clear();
            }
        }
    }

    contentItem: Item {
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                spacing: 16

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Anderes Event")
                    font.pixelSize: 26
                    font.weight: Font.Medium
                }
                // The list covers the top bar, so it says itself why it rests.
                BusyIndicator {
                    running: popup.admin.busy
                    visible: running
                }
                Label {
                    objectName: "listWaitingNote"
                    visible: popup.admin.waitingForGuests
                    text: qsTr("Wartet, bis die Gäste fertig sind …")
                }
                Button {
                    objectName: "closeEventList"
                    text: qsTr("Schließen")
                    onClicked: popup.close()
                }
            }

            // A refused switch or create can be fixed here, because the top bar's tick lies under the list.
            BrokenFileBanner {
                objectName: "listBrokenBanner"
                Layout.fillWidth: true
                admin: popup.admin
            }
            ProblemList {
                objectName: "listProblems"
                Layout.fillWidth: true
                Layout.maximumHeight: 120
                problems: popup.problems
            }

            ListView {
                objectName: "events"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                // A change ends by reading the events again, so nothing is picked while one runs.
                enabled: !popup.admin.busy
                model: popup.admin.events

                delegate: ItemDelegate {
                    id: entry

                    required property var modelData
                    readonly property bool running: entry.modelData.id === popup.admin.currentEvent

                    objectName: "event-" + entry.modelData.id
                    width: ListView.view.width
                    height: 64
                    // The mark sits at the right, so a long name never runs under it.
                    rightPadding: 96
                    // A delegate reads "&" as a shortcut mark, and the name is meant as written.
                    text: popup.eventLabel(entry.modelData).replace(/&/g, "&&")
                    // The running event is where the admin already is.
                    enabled: !entry.running
                    onClicked: popup.switchTo(entry.modelData.id)

                    Label {
                        objectName: "runningMark"
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        visible: entry.running
                        text: qsTr("läuft")
                    }
                }
            }

            Label {
                Layout.topMargin: 12
                text: qsTr("Neues Event")
                font.weight: Font.Medium
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                enabled: !popup.admin.busy

                TextField {
                    id: newName
                    objectName: "newEventName"
                    Layout.fillWidth: true
                    placeholderText: qsTr("Name")
                }
                // The view model checks the date and says so under this field.
                TextField {
                    id: newDate
                    objectName: "newEventDate"
                    Layout.preferredWidth: 220
                    placeholderText: "2026-11-14"
                }
                Button {
                    objectName: "createEvent"
                    text: qsTr("Anlegen")
                    enabled: newName.text !== ""
                    StyleVariation.variations: ["primary"]
                    onClicked: popup.create()
                }
            }
            FieldProblem {
                objectName: "newEventNameProblem"
                Layout.fillWidth: true
                text: popup.admin.newEventNameProblem
            }
            FieldProblem {
                objectName: "newEventDateProblem"
                Layout.fillWidth: true
                text: popup.admin.newEventProblem
            }
        }

        // The list lies outside the menu that counts the touches, so it counts its own.
        TouchWatcher {
            anchors.fill: parent
            z: 1
            onTouched: popup.admin.touch()
        }
    }
}
