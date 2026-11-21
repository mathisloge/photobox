// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// Asks guests to tell the staff before photos stop being saved. It is a big strip along the bottom edge, which the screens keep free.
Label {
    id: root

    required property var theme
    property bool active: false
    property real freeGigabytes: -1
    property bool savesFailing: false

    readonly property real unit: parent ? parent.height / 720 : 1
    // Saves that fail with an unknown space still need a text, so the unknown space reads like failing saves.
    readonly property bool failing: savesFailing || freeGigabytes < 0

    visible: active
    text: failing ? qsTr("Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid.")
                  : qsTr("Speicher fast voll: noch %1 GB frei. Bitte sagt dem Personal Bescheid.")
                        .arg(freeGigabytes.toLocaleString(Qt.locale("de_DE"), 'f', 1))
    textFormat: Text.PlainText
    wrapMode: Text.NoWrap
    // One line that shrinks for a long translation, so the strip keeps its height.
    fontSizeMode: Text.HorizontalFit
    minimumPixelSize: 22 * unit
    color: theme.paper
    font.pixelSize: 32 * unit
    font.bold: true
    height: 64 * unit
    padding: 8 * unit
    leftPadding: 24 * unit + badge.width
    rightPadding: 16 * unit
    verticalAlignment: Text.AlignVCenter

    Accessible.role: Accessible.AlertMessage
    Accessible.name: text

    background: Rectangle {
        radius: 16 * root.unit
        color: root.theme.ink
        border.width: 4 * root.unit
        border.color: Qt.alpha(root.theme.accent, root.pulse)
    }

    // A slow pulse on the border keeps the eye coming back without flashing.
    property real pulse: 1
    SequentialAnimation on pulse {
        running: root.visible
        loops: Animation.Infinite
        NumberAnimation { to: 0.5; duration: 1400; easing.type: Easing.InOutSine }
        NumberAnimation { to: 1; duration: 1400; easing.type: Easing.InOutSine }
    }

    // A second cue besides the colour, so the warning reads without it.
    Rectangle {
        id: badge
        x: 12 * root.unit
        anchors.verticalCenter: parent.verticalCenter
        width: 48 * root.unit
        height: width
        radius: width / 2
        color: root.theme.accent

        Label {
            anchors.centerIn: parent
            text: "!"
            color: "white"
            font.bold: true
            font.pixelSize: 34 * root.unit
        }
    }
}
