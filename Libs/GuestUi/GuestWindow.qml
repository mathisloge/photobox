// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import Photobox.Bridge

ApplicationWindow {
    id: window

    readonly property GuestViewModel guest: Backend.guest

    width: 1280
    height: 720
    visible: true
    color: "black"
    title: qsTr("Photobox")

    IdleScreen {
        id: idleScreen
        anchors.fill: parent
        sessions: window.guest.sessions
        acceptsInput: window.guest.screen === GuestViewModel.Idle && window.guest.cameraReady
        visible: window.guest.screen !== GuestViewModel.Preview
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

    PreviewScreen {
        anchors.fill: parent
        source: window.guest.previewSource
        visible: window.guest.screen === GuestViewModel.Preview
    }

    WaitingOverlay {
        anchors.fill: parent
        // Also shown before a session, so guests know why they cannot start one.
        active: window.guest.screen === GuestViewModel.WaitingForCamera
                || (window.guest.screen === GuestViewModel.Idle && !window.guest.cameraReady)
    }
}
