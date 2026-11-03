// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// The round number in front of a step.
Label {
    id: root

    required property var theme
    property real unit: 1

    width: 26 * unit
    height: width
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    color: theme.paper
    font.bold: true
    font.pixelSize: 15 * unit

    background: Rectangle {
        radius: width / 2
        color: root.theme.ink
    }
}
