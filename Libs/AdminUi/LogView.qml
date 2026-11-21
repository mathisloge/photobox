// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// The newest log lines over the whole menu. It reads the log only while it is open.
QQC.Popup {
    id: view

    required property var admin
    // A line as the log writes it: time with nanoseconds, [thread], file:line, LOG_<level>, logger and message.
    readonly property var linePattern: /^(\d{2}:\d{2}:\d{2})\S*\s+\[[^\]]*\]\s+\S+\s+LOG_(\w+)\s+\S+ +(.*)$/

    // The staff needs the time and the message. A line in another form is shown whole, so nothing is lost.
    function parsed(line) {
        const match = view.linePattern.exec(line);
        if (!match)
            return { time: "", level: "", message: line };
        return { time: match[1], level: match[2], message: match[3] };
    }

    function markColor(level) {
        if (level === "WARNING")
            return StyleKit.style.accent;
        if (level === "ERROR" || level === "CRITICAL")
            return StyleKit.style.alarm;
        return "transparent";
    }

    parent: QQC.Overlay.overlay
    x: 0
    y: 0
    width: parent?.width ?? implicitWidth
    height: parent?.height ?? implicitHeight
    padding: 16
    modal: true
    closePolicy: QQC.Popup.CloseOnEscape
    // It lies on the window's overlay, outside the menu that sets the size.
    font.pixelSize: 20

    background: Rectangle {
        color: StyleKit.style.paper
    }

    contentItem: Item {
        ColumnLayout {
            anchors.fill: parent
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Protokoll")
                    font.pixelSize: 26
                    font.weight: Font.Medium
                }
                Button {
                    objectName: "closeLog"
                    text: qsTr("Schließen")
                    onClicked: view.close()
                }
            }

            // The newest line comes first. While the admin reads further down, the list holds still.
            ListView {
                id: log
                objectName: "log"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                reuseItems: true
                spacing: 6
                boundsBehavior: Flickable.StopAtBounds
                // The style draws a scroll bar even when every line fits.
                QQC.ScrollBar.vertical: ScrollBar {
                    id: scrollBar
                    visible: log.contentHeight > log.height
                }
                delegate: RowLayout {
                    id: line

                    required property string modelData
                    readonly property var parts: view.parsed(line.modelData)

                    // The scroll bar lies over the lines, so they leave it room.
                    width: ListView.view.width - (scrollBar.visible ? scrollBar.width + 8 : 0)
                    spacing: 12

                    // A warning gets the accent and an error the alarm red, so they stand out while the list scrolls.
                    Rectangle {
                        objectName: "logMark"
                        Layout.preferredWidth: 6
                        Layout.fillHeight: true
                        radius: 3
                        color: view.markColor(line.parts.level)
                        Accessible.ignored: true
                    }
                    Label {
                        objectName: "logTime"
                        Layout.alignment: Qt.AlignTop
                        visible: text !== ""
                        text: line.parts.time
                        font.pixelSize: 17
                        font.family: "monospace"
                        opacity: 0.7
                    }
                    // Log text is no markup.
                    Label {
                        objectName: "logMessage"
                        Layout.fillWidth: true
                        text: line.parts.message
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        font.pixelSize: 17
                    }
                }
            }
        }

        // The log lies outside the menu that counts the touches, so reading it counts its own.
        TouchWatcher {
            anchors.fill: parent
            z: 1
            onTouched: view.admin.touch()
        }
    }

    Binding {
        target: log
        property: "model"
        value: view.admin.logLines
        when: log.atYBeginning
        restoreMode: Binding.RestoreNone
    }

    // The log changes all the time, so the view reads it again while it shows.
    Timer {
        interval: 2000
        repeat: true
        triggeredOnStart: true
        running: view.opened
        onTriggered: view.admin.refreshLog()
    }
}
