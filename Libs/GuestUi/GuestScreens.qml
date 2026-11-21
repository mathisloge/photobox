// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import Photobox.Bridge

// Every guest screen, stacked in the order guests see them. The window only adds what is not for guests.
Item {
    id: root

    required property var guest
    required property var theme
    // The admin menu covers it whole, so the live view does not draw behind it.
    property bool covered: false
    readonly property alias videoSink: idleScreen.videoSink

    signal sessionRequested(string sessionId)

    readonly property bool presenting: guest.screen === GuestViewModel.Presentation
    readonly property bool assembling: guest.screen === GuestViewModel.Processing
    readonly property bool shotBig: guest.screen === GuestViewModel.ShotPreview
    // The counter belongs to taking photos, not to the finished result.
    readonly property bool counting: guest.screen === GuestViewModel.Countdown || guest.screen === GuestViewModel.Capturing
                                     || guest.screen === GuestViewModel.ShotPreview
    // What the warning takes from the bottom edge, so the screens keep their own text clear of it.
    readonly property real reservedBottom: spaceWarning.visible ? spaceWarning.height + 2 * spaceWarning.anchors.margins : 0
    readonly property bool taking: counting || guest.screen === GuestViewModel.WaitingForPress

    IdleScreen {
        id: idleScreen
        anchors.fill: parent
        theme: root.theme
        sessions: root.guest.sessions
        shots: root.guest.recentShots
        eventName: root.guest.eventName
        anyBuzzer: root.guest.anyBuzzer
        fullScreen: root.guest.screen !== GuestViewModel.Idle
        acceptsInput: root.guest.screen === GuestViewModel.Idle && root.guest.cameraReady
        paused: root.guest.paused
        // The sheet covers the live view while the box needs its strength for the collage,
        // and a shot shown big would only compete with it.
        visible: !root.presenting && !root.assembling && !root.shotBig && !root.covered
        onSessionRequested: sessionId => root.sessionRequested(sessionId)
    }

    PaperBackground {
        objectName: "previewPaper"
        anchors.fill: parent
        visible: root.shotBig
        paper: root.theme.paper
    }

    ShotStack {
        id: shotStack
        objectName: "shotStack"
        anchors.fill: parent
        visible: root.taking
        shots: root.guest.stackedShots
        big: root.guest.screen === GuestViewModel.ShotPreview ? root.guest.previewSource : ""
    }

    CountdownOverlay {
        objectName: "countdownOverlay"
        anchors.centerIn: parent
        theme: root.theme
        // A paused countdown keeps its number, which must not show through the waiting overlay.
        value: root.guest.screen === GuestViewModel.Countdown ? root.guest.countdown : 0
    }

    Presentation {
        anchors.fill: parent
        visible: root.presenting
        guest: root.guest
        theme: root.theme
        reservedBottom: root.reservedBottom
    }

    ShotStatus {
        anchors.fill: parent
        theme: root.theme
        reservedBottom: root.reservedBottom
        shot: root.guest.shot
        shots: root.counting ? root.guest.shots : 0
        waiting: root.guest.screen === GuestViewModel.WaitingForPress
    }

    CollageAssembly {
        objectName: "collageAssembly"
        anchors.fill: parent
        visible: root.assembling
        theme: root.theme
        shots: root.guest.stackedShots
        slotBoxes: root.guest.slotBoxes
        aspect: root.guest.collageAspect
        flightStart: shotStack.place
        startTilts: shotStack.tilts
    }

    // Guests without a buzzer tap anywhere for the next photo.
    TapHandler {
        enabled: root.guest.screen === GuestViewModel.WaitingForPress
        onTapped: root.guest.press()
    }

    // Above the screens and below the waiting overlay, which has to cover everything.
    SpaceWarning {
        id: spaceWarning
        objectName: "spaceWarning"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12 * spaceWarning.unit
        theme: root.theme
        active: root.guest.spaceWarning
        freeGigabytes: root.guest.freeGigabytes
        savesFailing: root.guest.savesFailing
    }

    WaitingOverlay {
        objectName: "waitingOverlay"
        anchors.fill: parent
        // Also shown before a session, so guests know why they cannot start one.
        active: root.guest.screen === GuestViewModel.WaitingForCamera
                || (root.guest.screen === GuestViewModel.Idle && !root.guest.cameraReady)
    }
}
