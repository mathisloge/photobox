// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit

// A field's caption. It carries a mark while the field holds an edit that is not saved yet.
Label {
    id: label

    property bool changed: false

    // Room for the mark, so a long caption never runs under it.
    rightPadding: label.changed ? mark.width + 8 : 0

    // The style gives it the accent, so the caption holds no colour of its own.
    Rectangle {
        id: mark
        objectName: "changedMark"
        x: label.leftPadding + label.contentWidth + 8
        anchors.verticalCenter: parent.verticalCenter
        visible: label.changed
        width: markStyle.background.width
        height: markStyle.background.height
        radius: markStyle.background.radius
        color: markStyle.background.color
        Accessible.role: Accessible.Indicator
        Accessible.name: qsTr("Geändert")

        StyleReader {
            id: markStyle
            controlType: StyleKit.style.changedMarkType
        }
    }
}
