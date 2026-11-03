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

    GuestScreens {
        id: screens
        anchors.fill: parent
        guest: window.guest
        theme: guestTheme
        covered: adminOverlay.opened
        onSessionRequested: sessionId => window.guest.startSession(sessionId)
    }

    Binding {
        target: window.guest.liveView
        property: "videoSink"
        value: screens.videoSink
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
