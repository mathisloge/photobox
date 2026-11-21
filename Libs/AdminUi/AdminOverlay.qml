// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// The admin menu over the whole guest screen. Locked until the PIN is typed.
Popup {
    id: overlay

    required property var admin
    // The camera's frames, which the camera page shows while it is open.
    property var liveView: null
    // Set once the admin confirmed that a broken box.json or event file may be replaced.
    property bool replaceBroken: false
    // How long the locked PIN pad waits for a press before it gives the screen back to the guests.
    property int lockedTimeout: 60000

    parent: QQC.Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 1280
    height: parent ? parent.height : 720
    modal: true
    closePolicy: Popup.NoAutoClose
    padding: 24
    // The box's look applies application-wide, but only to files that import StyleKit's controls.
    StyleKit.style: PhotoboxStyle {}
    font.pixelSize: 20

    // A fresh box has no PIN yet, so the menu opens at once and asks for one. A box.json that cannot be read
    // never opens it this way, because its PIN is unknown.
    onOpened: {
        if (!overlay.admin.pinSet && !overlay.admin.repairNeeded)
            overlay.admin.unlock("");
    }
    // Closing locks it again, so the next person needs the PIN and sees nothing of the last one's.
    onClosed: {
        overlay.admin.lock();
        overlay.replaceBroken = false;
        lockScreen.clear();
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
        LockScreen {
            id: lockScreen
            objectName: "lockScreen"
            anchors.centerIn: parent
            visible: !overlay.admin.unlocked
            lockedSeconds: overlay.admin.lockedSeconds
            repairNeeded: overlay.admin.repairNeeded
            onEntered: pin => lockScreen.wrongPin = !overlay.admin.unlock(pin)
            onBack: overlay.close()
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
            // A broken file is kept until the admin allows replacing it. "Übernehmen" writes the event's file and
            // box.json, the PIN and switching or creating an event write box.json.
            RowLayout {
                objectName: "brokenBanner"
                visible: overlay.admin.boxBroken || overlay.admin.eventBroken
                Label {
                    visible: overlay.admin.boxBroken
                    text: qsTr("box.json konnte nicht gelesen werden")
                    StyleVariation.variations: ["danger"]
                }
                Label {
                    visible: overlay.admin.eventBroken
                    text: qsTr("Die Datei dieses Events konnte nicht gelesen werden")
                    StyleVariation.variations: ["danger"]
                }
                CheckBox {
                    objectName: "replaceBroken"
                    text: qsTr("Beim nächsten Speichern ersetzen")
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
                    enabled: !overlay.admin.busy
                    onClicked: newPinPopup.open()
                }
            }
            ProblemList {
                Layout.fillWidth: true
                Layout.maximumHeight: 160
                problems: overlay.admin.problems
            }

            TabBar {
                id: tabs
                objectName: "tabs"
                Layout.fillWidth: true
                TabButton {
                    text: qsTr("Event")
                }
                TabButton {
                    text: qsTr("Sessions")
                }
                TabButton {
                    text: qsTr("WLAN")
                }
                TabButton {
                    text: qsTr("Drucker")
                }
                TabButton {
                    text: qsTr("ESPHome")
                }
                TabButton {
                    text: qsTr("Speicher")
                }
                TabButton {
                    text: qsTr("Kamera")
                }
                TabButton {
                    text: qsTr("Status")
                }
            }
            // While a change runs, the pages that edit hold still, because its end loads the saved values
            // again and would drop whatever was typed meanwhile. The status stays usable.
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: tabs.currentIndex

                EventPage {
                    objectName: "eventPage"
                    enabled: !overlay.admin.busy
                    admin: overlay.admin
                    replaceBroken: overlay.replaceBroken
                }
                SessionsPage {
                    objectName: "sessionsPage"
                    enabled: !overlay.admin.busy
                    admin: overlay.admin
                }
                WifiPage {
                    objectName: "wifiPage"
                    enabled: !overlay.admin.busy
                    admin: overlay.admin
                }
                PrinterPage {
                    objectName: "printerPage"
                    enabled: !overlay.admin.busy
                    admin: overlay.admin
                }
                EspHomePage {
                    objectName: "espHomePage"
                    enabled: !overlay.admin.busy
                    admin: overlay.admin
                }
                StoragePage {
                    objectName: "storagePage"
                    enabled: !overlay.admin.busy
                    admin: overlay.admin
                }
                CameraPage {
                    objectName: "cameraPage"
                    enabled: !overlay.admin.busy
                    admin: overlay.admin
                    liveView: overlay.liveView
                }
                StatusPage {
                    objectName: "statusPage"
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
                    onClicked: overlay.admin.apply(overlay.replaceBroken)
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

        // Any touch keeps the menu open. Presses in a ComboBox's list land outside it and do not count,
        // but the one that opened the list does.
        TouchWatcher {
            anchors.fill: parent
            z: 1
            onTouched: {
                overlay.admin.touch();
                if (lockedIdle.running)
                    lockedIdle.restart();
            }
        }
    }

    NewPinPopup {
        id: newPinPopup
        objectName: "newPinPopup"
        onChosen: pin => overlay.admin.setPin(pin, overlay.replaceBroken)
        onTouched: overlay.admin.touch()
    }
}
