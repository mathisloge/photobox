// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The event's look for every guest screen, so none of them holds a colour or font of its own.
QtObject {
    id: theme

    required property var guest
    readonly property color paper: guest.paperColor
    readonly property color ink: guest.inkColor
    readonly property color accent: guest.accentColor
    // An event's own font may be missing or broken, and guests must never see that.
    readonly property string titleFamily: eventFont.status === FontLoader.Ready ? eventFont.name : bundledFont.name

    readonly property FontLoader eventFont: FontLoader {
        source: theme.guest.titleFont
    }
    readonly property FontLoader bundledFont: FontLoader {
        source: Qt.resolvedUrl("Fonts/GreatVibes-Regular.ttf")
    }
}
