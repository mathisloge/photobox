// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The admin menu over the whole guest screen. Locked until the PIN is typed.
Popup {
    id: overlay

    required property var admin
    // Set once the admin confirmed that a broken box.json may be replaced.
    property bool replaceBroken: false
    property bool wrongPin: false
    // How long the locked PIN pad waits for a press before it gives the screen back to the guests.
    property int lockedTimeout: 60000

    // Says where a problem belongs, so one that no page shows next to its field is still understood.
    function describe(problem) {
        let where = problem.file;
        if (problem.line > 0)
            where = "%1:%2".arg(where).arg(problem.line);
        if (problem.field !== "")
            where = where === "" ? problem.field : "%1 %2".arg(where).arg(problem.field);
        return where === "" ? problem.message : qsTr("%1: %2", "where a problem is, and what it is").arg(where).arg(problem.message);
    }

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 1280
    height: parent ? parent.height : 720
    modal: true
    closePolicy: Popup.NoAutoClose
    padding: 24

    // A fresh box has no PIN yet, so the menu opens at once and asks for one.
    onOpened: {
        if (!overlay.admin.pinSet)
            overlay.admin.unlock("");
    }
    // Closing locks it again, so the next person needs the PIN and sees nothing of the last one's.
    onClosed: {
        overlay.admin.lock();
        overlay.wrongPin = false;
        overlay.replaceBroken = false;
        pinPad.clear();
        // It lies on the window's overlay, not in this menu, so it would stay open over the guests.
        newPinPopup.close();
    }
    // The view model locks on its own after a while without a touch, and the menu closes with it.
    Connections {
        target: overlay.admin
        function onUnlockedChanged() {
            if (!overlay.admin.unlocked && overlay.opened)
                overlay.close();
        }
    }
    Timer {
        id: lockedIdle
        objectName: "lockedIdle"
        interval: overlay.lockedTimeout
        running: overlay.opened && !overlay.admin.unlocked
        onTriggered: overlay.close()
    }

    contentItem: Item {
        ColumnLayout {
            anchors.centerIn: parent
            visible: !overlay.admin.unlocked
            spacing: 16

            PinPad {
                id: pinPad
                objectName: "pinPad"
                Layout.alignment: Qt.AlignHCenter
                lockedSeconds: overlay.admin.lockedSeconds
                onEntered: pin => overlay.wrongPin = !overlay.admin.unlock(pin)
            }
            Label {
                Layout.alignment: Qt.AlignHCenter
                visible: overlay.wrongPin && overlay.admin.lockedSeconds === 0
                text: qsTr("Falsche PIN")
                color: "red"
            }
            Button {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Zurück")
                onClicked: overlay.close()
            }
        }

        ColumnLayout {
            anchors.fill: parent
            visible: overlay.admin.unlocked
            spacing: 12

            Label {
                objectName: "waitingBanner"
                Layout.fillWidth: true
                visible: overlay.admin.waitingForGuests
                text: qsTr("Wartet, bis die Gäste fertig sind …")
            }
            RowLayout {
                objectName: "brokenBanner"
                visible: overlay.admin.boxBroken
                Label {
                    text: qsTr("box.json konnte nicht gelesen werden")
                    color: "red"
                }
                // Only these changes write box.json. Applying the event's own values leaves it alone.
                CheckBox {
                    text: qsTr("Ersetzen beim Festlegen der PIN und beim Wechseln oder Anlegen eines Events")
                    checked: overlay.replaceBroken
                    onToggled: overlay.replaceBroken = checked
                }
            }
            RowLayout {
                objectName: "pinBanner"
                visible: !overlay.admin.pinSet
                Label {
                    text: qsTr("Bitte eine PIN festlegen")
                }
                // The same pad as for unlocking, so a box without a keyboard can set one.
                Button {
                    objectName: "setPin"
                    text: qsTr("PIN festlegen")
                    onClicked: newPinPopup.open()
                }
            }
            // Every problem, also those of fields no page shows, so a refused Apply always says why.
            // A long list scrolls, so the buttons below always stay on the screen.
            ScrollView {
                objectName: "problems"
                Layout.fillWidth: true
                Layout.preferredHeight: problemColumn.implicitHeight
                Layout.maximumHeight: 160
                visible: problemColumn.implicitHeight > 0
                contentWidth: availableWidth

                ColumnLayout {
                    id: problemColumn
                    width: parent.width
                    Repeater {
                        model: overlay.admin.problems
                        delegate: Label {
                            required property var modelData
                            objectName: "problem"
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: overlay.describe(modelData)
                            color: "red"
                        }
                    }
                }
            }

            TabBar {
                id: tabs
                Layout.fillWidth: true
                TabButton {
                    text: qsTr("Event")
                }
                TabButton {
                    text: qsTr("Sessions")
                }
                TabButton {
                    text: qsTr("Status")
                }
            }
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: tabs.currentIndex

                EventPage {
                    admin: overlay.admin
                    replaceBroken: overlay.replaceBroken
                }
                SessionsPage {
                    admin: overlay.admin
                }
                StatusPage {
                    admin: overlay.admin
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                BusyIndicator {
                    running: overlay.admin.busy
                    visible: running
                }
                Button {
                    text: qsTr("Übernehmen")
                    enabled: !overlay.admin.busy
                    onClicked: overlay.admin.applyEvent()
                }
                Button {
                    text: qsTr("Verwerfen")
                    enabled: !overlay.admin.busy
                    onClicked: overlay.admin.discard()
                }
                Button {
                    text: qsTr("Schließen")
                    onClicked: overlay.close()
                }
            }
        }

        // Any touch keeps the menu open. It lies above the controls, because they take their presses
        // before a handler below them sees one. A PointHandler only watches, so the presses still reach them.
        // Presses in a ComboBox's list land outside this item and do not count, but the one that opened it does.
        Item {
            anchors.fill: parent
            z: 1
            PointHandler {
                onActiveChanged: {
                    if (!active)
                        return;
                    overlay.admin.touch();
                    if (lockedIdle.running)
                        lockedIdle.restart();
                }
            }
        }
    }

    // The new PIN is typed twice, because a typo would lock the admin out of a box without a keyboard.
    Popup {
        id: newPinPopup

        property string first: ""
        property bool tooShort: false
        property bool mismatch: false

        function takePin(pin) {
            tooShort = pin.length < 4;
            if (tooShort)
                return;
            if (first === "") {
                first = pin;
                mismatch = false;
                return;
            }
            mismatch = pin !== first;
            first = "";
            if (mismatch)
                return;
            overlay.admin.setPin(pin, overlay.replaceBroken);
            close();
        }

        objectName: "newPinPopup"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        padding: 24
        onClosed: {
            first = "";
            tooShort = false;
            mismatch = false;
            newPin.clear();
        }

        contentItem: Item {
            implicitWidth: newPinColumn.implicitWidth
            implicitHeight: newPinColumn.implicitHeight

            ColumnLayout {
                id: newPinColumn
                anchors.fill: parent
                spacing: 12
                Label {
                    objectName: "newPinTitle"
                    Layout.alignment: Qt.AlignHCenter
                    text: newPinPopup.first === "" ? qsTr("Neue PIN, 4 bis 8 Ziffern") : qsTr("PIN wiederholen")
                }
                PinPad {
                    id: newPin
                    objectName: "newPin"
                    Layout.alignment: Qt.AlignHCenter
                    onEntered: pin => newPinPopup.takePin(pin)
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    visible: newPinPopup.tooShort
                    text: qsTr("Mindestens 4 Ziffern")
                    color: "red"
                }
                Label {
                    objectName: "newPinMismatch"
                    Layout.alignment: Qt.AlignHCenter
                    visible: newPinPopup.mismatch
                    text: qsTr("Die PINs stimmen nicht überein, bitte noch einmal")
                    color: "red"
                }
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Abbrechen")
                    onClicked: newPinPopup.close()
                }
            }

            // It lies outside the menu, so its presses keep the menu open on their own.
            Item {
                anchors.fill: parent
                z: 1
                PointHandler {
                    onActiveChanged: {
                        if (active)
                            overlay.admin.touch();
                    }
                }
            }
        }
    }
}
