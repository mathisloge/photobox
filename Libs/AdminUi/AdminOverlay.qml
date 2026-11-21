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
    // The page the rail shows, by its place in the rail.
    property int currentPage: 0
    // How long the locked PIN pad waits for a press before it gives the screen back to the guests.
    property int lockedTimeout: 60000
    // What leaves the open page once the admin answered the leave dialog and the view model lets it go.
    property var keptAction: null
    // The problems no page claims. The top bar shows them, and so does the event list that covers it.
    readonly property var unclaimedProblems: overlay.admin.problems.filter(problem => !stack.children.some(page => page.claimsField(problem.field)))

    parent: QQC.Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 1280
    height: parent ? parent.height : 720
    modal: true
    closePolicy: Popup.NoAutoClose
    // The top bar and the rail reach the edges, and each page brings its own margins.
    // The style sets each side's padding on its own, so each side is cleared here as well.
    padding: 0
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0
    // The box's look applies application-wide, but only to files that import StyleKit's controls.
    StyleKit.style: PhotoboxStyle {}
    font.pixelSize: 20

    // Goes to a page, once the open page lets the admin leave it.
    function show(index) {
        overlay.guard(() => {
            overlay.currentPage = index;
        });
    }

    // Runs what leaves the open page, or keeps it and asks first while the page holds unsaved edits.
    function guard(action) {
        if (overlay.admin.requestLeave()) {
            overlay.keptAction = null;
            action();
            return;
        }
        overlay.keptAction = action;
        leaveDialog.label = overlay.admin.openSection?.label ?? "";
        leaveDialog.open();
    }

    function askNewPin() {
        newPinPopup.open();
    }

    // The menu is opened mostly to see how the box is doing, so it starts on the status.
    onAboutToShow: overlay.currentPage = 0
    // A fresh box has no PIN yet, so the menu opens at once and asks for one. A box.json that cannot be read
    // never opens it this way, because its PIN is unknown.
    onOpened: {
        if (!overlay.admin.pinSet && !overlay.admin.repairNeeded)
            overlay.admin.unlock("");
    }
    // Closing locks it again, so the next person needs the PIN and sees nothing of the last one's.
    onClosed: {
        overlay.admin.lock();
        lockScreen.clear();
        // It lies on the window's overlay, not in this menu, so it would stay open over the guests.
        newPinPopup.close();
        // Nobody is left to answer, and a save that ends later must not move the next person's menu.
        leaveDialog.close();
        overlay.keptAction = null;
    }
    // The view model locks on its own after a while without a touch, and the menu closes with it.
    Connections {
        target: overlay.admin
        function onUnlockedChanged() {
            if (!overlay.admin.unlocked && overlay.opened)
                overlay.close();
        }
        // The open page's edits were saved or discarded, so what was kept may leave it now.
        function onLeaveAllowed() {
            const action = overlay.keptAction;
            overlay.keptAction = null;
            if (action)
                action();
        }
    }
    // The view model knows only the shown page's section, which it saves before the menu leaves.
    Binding {
        target: overlay.admin
        property: "openSection"
        value: stack.children[overlay.currentPage]?.section ?? null
    }
    Timer {
        id: lockedIdle
        objectName: "lockedIdle"
        interval: overlay.lockedTimeout
        running: overlay.opened && !overlay.admin.unlocked
        onTriggered: overlay.close()
    }
    // Some rows change without a report, such as the event folder's, so the dots follow them on every page.
    Timer {
        objectName: "statusTimer"
        interval: 2000
        repeat: true
        triggeredOnStart: true
        running: overlay.opened && overlay.admin.unlocked
        onTriggered: overlay.admin.refreshStatus()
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
            spacing: 0

            TopBar {
                objectName: "topBar"
                Layout.fillWidth: true
                admin: overlay.admin
                unclaimed: overlay.unclaimedProblems
                onCloseAsked: overlay.guard(() => overlay.close())
                onPinAsked: overlay.askNewPin()
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                AdminRail {
                    objectName: "rail"
                    Layout.preferredWidth: 240
                    Layout.fillHeight: true
                    pages: stack.children
                    current: overlay.currentPage
                    onChosen: index => overlay.show(index)
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    // In the rail's order. Each page says where it belongs and what it answers for.
                    StackLayout {
                        id: stack
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        currentIndex: overlay.currentPage

                        StatusPage {
                            objectName: "statusPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        CameraPage {
                            objectName: "cameraPage"
                            admin: overlay.admin
                            menu: overlay
                            liveView: overlay.liveView
                        }
                        PrinterPage {
                            objectName: "printerPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        StoragePage {
                            objectName: "storagePage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        EspHomePage {
                            objectName: "espHomePage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        EventPage {
                            objectName: "eventPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        SessionsPage {
                            objectName: "sessionsPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        TimingPage {
                            objectName: "timingPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        LookPage {
                            objectName: "lookPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        WifiPage {
                            objectName: "wifiPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                        BoxPage {
                            objectName: "boxPage"
                            admin: overlay.admin
                            menu: overlay
                        }
                    }
                    // A page without a section of its own still saves through the menu's one pair of buttons.
                    RowLayout {
                        id: menuButtons

                        readonly property var shown: stack.children[stack.currentIndex]

                        Layout.alignment: Qt.AlignRight
                        Layout.margins: 16
                        visible: (menuButtons.shown?.editing ?? false) && !menuButtons.shown.section
                        spacing: 12

                        BusyIndicator {
                            running: overlay.admin.busy
                            visible: running
                        }
                        Button {
                            text: qsTr("Verwerfen")
                            enabled: !overlay.admin.busy
                            onClicked: overlay.admin.discard()
                        }
                        Button {
                            text: qsTr("Übernehmen")
                            enabled: !overlay.admin.busy
                            StyleVariation.variations: ["primary"]
                            onClicked: overlay.admin.apply(overlay.admin.replaceBroken)
                        }
                    }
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

    LeaveDialog {
        id: leaveDialog
        objectName: "leaveDialog"
        admin: overlay.admin
        // Zurück drops what was kept. The other answers wait for the view model to let the menu go.
        onAnswered: answer => {
            if (answer === 0)
                overlay.keptAction = null;
            overlay.admin.answerLeave(answer);
        }
    }

    NewPinPopup {
        id: newPinPopup
        objectName: "newPinPopup"
        onChosen: pin => overlay.admin.setPin(pin, overlay.admin.replaceBroken)
        onTouched: overlay.admin.touch()
    }
}
