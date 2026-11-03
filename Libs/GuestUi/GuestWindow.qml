// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import Photobox.Admin
import Photobox.Bridge

ApplicationWindow {
    id: window

    readonly property GuestViewModel guest: Backend.guest

    width: 1280
    height: 720
    visible: true
    color: "black"
    title: qsTr("Photobox")

    Theme {
        id: guestTheme
        guest: window.guest
    }

    IdleScreen {
        id: idleScreen
        anchors.fill: parent
        theme: guestTheme
        sessions: window.guest.sessions
        shots: window.guest.recentShots
        eventName: window.guest.eventName
        anyBuzzer: window.guest.anyBuzzer
        fullScreen: window.guest.screen !== GuestViewModel.Idle
        acceptsInput: window.guest.screen === GuestViewModel.Idle && window.guest.cameraReady
        paused: window.guest.paused
        // The admin menu covers it whole, so the live view does not draw behind it.
        visible: window.guest.screen !== GuestViewModel.Presentation && window.guest.screen !== GuestViewModel.ShotPreview
                 && !adminOverlay.opened
        onSessionRequested: sessionId => window.guest.startSession(sessionId)
    }

    Binding {
        target: window.guest.liveView
        property: "videoSink"
        value: idleScreen.videoSink
    }

    CountdownOverlay {
        anchors.centerIn: parent
        // A paused countdown keeps its number, which must not show through the waiting overlay.
        value: window.guest.screen === GuestViewModel.Countdown ? window.guest.countdown : 0
    }

    readonly property bool offeringPrints: window.guest.screen === GuestViewModel.Presentation && window.guest.printOffered
    readonly property bool offeringPhone: window.guest.screen === GuestViewModel.Presentation && window.guest.phoneOffered

    PreviewScreen {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        // The blocks take the right third while either of them shows.
        width: window.offeringPrints || window.offeringPhone ? parent.width * 2 / 3 : parent.width
        source: window.guest.previewSource
        visible: window.guest.screen === GuestViewModel.Presentation || window.guest.screen === GuestViewModel.ShotPreview
    }

    Column {
        id: blocks
        anchors.right: parent.right
        anchors.rightMargin: 32
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width / 3 - 64
        spacing: 24

        PrintBlock {
            id: printBlock
            width: parent.width
            visible: window.offeringPrints
            copies: window.guest.copies
            maxCopies: window.guest.maxCopies
            sent: window.guest.printSent
            confirmMs: window.guest.printConfirmMs
            onTapped: window.guest.press()
        }

        PhoneBlock {
            width: parent.width
            // Both blocks must fit the screen, so the codes take what the print block leaves.
            maxHeight: window.height - 64 - (printBlock.visible ? printBlock.height + blocks.spacing : 0)
            visible: window.offeringPhone
            wifiSource: window.guest.wifiQrSource
            downloadSource: window.guest.downloadQrSource
            downloadUrl: window.guest.downloadUrl
        }
    }

    ShotStatus {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 48
        shot: window.guest.shot
        // The counter belongs to taking photos, not to the finished result.
        shots: window.guest.screen === GuestViewModel.Countdown || window.guest.screen === GuestViewModel.Capturing
               || window.guest.screen === GuestViewModel.ShotPreview ? window.guest.shots : 0
        waiting: window.guest.screen === GuestViewModel.WaitingForPress
    }

    Label {
        anchors.centerIn: parent
        visible: window.guest.screen === GuestViewModel.Processing
        text: qsTr("Deine Collage entsteht …")
        color: "white"
        font.pixelSize: 64
    }

    // Guests without a buzzer tap anywhere for the next photo.
    TapHandler {
        enabled: window.guest.screen === GuestViewModel.WaitingForPress
        onTapped: window.guest.press()
    }

    WaitingOverlay {
        anchors.fill: parent
        // Also shown before a session, so guests know why they cannot start one.
        active: window.guest.screen === GuestViewModel.WaitingForCamera
                || (window.guest.screen === GuestViewModel.Idle && !window.guest.cameraReady)
    }

    // The admin menu hides behind a long press in a corner, so guests do not stumble into it.
    // The handler only watches, so a guest's tap there still counts as "next photo".
    Item {
        objectName: "adminCorner"
        anchors.left: parent.left
        anchors.top: parent.top
        width: 120
        height: 120
        TapHandler {
            longPressThreshold: 3
            onLongPressed: adminOverlay.open()
        }
    }

    // For a box without a touch screen.
    Shortcut {
        sequence: "Ctrl+Shift+A"
        onActivated: adminOverlay.open()
    }

    AdminOverlay {
        id: adminOverlay
        admin: Backend.admin
        liveView: window.guest.liveView
    }
}
