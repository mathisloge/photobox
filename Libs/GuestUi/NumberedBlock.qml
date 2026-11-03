// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// A heading in the event's font, with the block's steps beneath it.
Column {
    id: root

    required property var theme
    property string title
    // Pixels for one pixel of a 720p screen, so 720p and 1080p look alike.
    property real unit: 1
    readonly property real titleHeight: titleLabel.height

    spacing: 10 * unit

    Label {
        id: titleLabel
        objectName: "blockTitle"
        width: parent.width
        // Fixed, so another font for the event does not move what lies beneath.
        height: font.pixelSize * 1.4
        verticalAlignment: Text.AlignVCenter
        text: root.title
        elide: Text.ElideRight
        color: root.theme.ink
        font.family: root.theme.titleFamily
        font.pixelSize: 44 * root.unit
    }
}
