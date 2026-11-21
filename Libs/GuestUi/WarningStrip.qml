// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic

// Asks guests to tell the staff about a problem. It is a big strip along the bottom edge, which the screens keep free.
// Several warnings take turns, each for a few seconds, with a counter beside the text.
Label {
    id: root

    required property var theme
    // Each entry is a map with the keys id and text, most important first.
    property var warnings: []
    property int cycleInterval: 5000

    readonly property string shownId: d.shownId
    readonly property real unit: parent ? parent.height / 720 : 1

    visible: warnings.length > 0
    text: d.shown ? d.shown.text : ""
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
    rightPadding: 16 * unit + (counter.visible ? counter.width + 8 * unit : 0)
    verticalAlignment: Text.AlignVCenter

    onWarningsChanged: d.follow()
    Component.onCompleted: d.follow()

    // The strip follows the shown warning by its id, so a change elsewhere in the list does not make the text jump.
    QtObject {
        id: d

        property string shownId: ""
        property var knownIds: []
        readonly property var shown: root.warnings.find(w => w.id === shownId)
        readonly property int place: root.warnings.findIndex(w => w.id === shownId) + 1

        function show(id) {
            shownId = id;
            if (cycle.running)
                cycle.restart();
        }

        function follow() {
            const ids = root.warnings.map(w => w.id);
            const previous = knownIds;
            knownIds = ids;
            if (ids.length === 0) {
                shownId = "";
            } else if (ids.some(id => !previous.includes(id))) {
                show(ids[0]);
            } else if (!ids.includes(shownId)) {
                // The warnings that came after the lost one in the old order are next in line.
                const after = previous.slice(previous.indexOf(shownId) + 1).find(id => ids.includes(id));
                show(after !== undefined ? after : ids[0]);
            }
        }

        function advance() {
            const next = root.warnings[place % root.warnings.length];
            shownId = next.id;
        }
    }

    Timer {
        id: cycle
        interval: root.cycleInterval
        repeat: true
        running: root.warnings.length >= 2
        onTriggered: d.advance()
    }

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

    Label {
        id: counter
        objectName: "warningCounter"
        anchors.right: parent.right
        anchors.rightMargin: 16 * root.unit
        anchors.verticalCenter: parent.verticalCenter
        visible: root.warnings.length >= 2
        text: "%1/%2".arg(d.place).arg(root.warnings.length)
        color: root.theme.paper
        font.pixelSize: 28 * root.unit
    }
}
