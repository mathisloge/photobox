// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// White paper with a soft edge beneath it. A darker Rectangle, because shaders cost a Pi more than they show.
Rectangle {
    id: root

    property bool shadowed: true

    antialiasing: true
    color: "#fffdf8"

    Rectangle {
        z: -1
        y: root.height * 0.012
        width: root.width
        height: root.height
        visible: root.shadowed
        antialiasing: true
        color: "#333a2216"
    }
}
