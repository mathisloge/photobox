// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// The newest log lines over the whole menu. It reads the log only while it is open.
QQC.Popup {
    id: view

    required property var admin

    parent: QQC.Overlay.overlay
    x: 0
    y: 0
    width: parent?.width ?? implicitWidth
    height: parent?.height ?? implicitHeight
    padding: 16
    modal: true
    closePolicy: QQC.Popup.CloseOnEscape

    background: Rectangle {
        color: StyleKit.style.paper
    }

    contentItem: ColumnLayout {
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: qsTr("Protokoll")
                font.bold: true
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
            // The style draws a scroll bar even when every line fits.
            QQC.ScrollBar.vertical: ScrollBar {
                visible: log.contentHeight > log.height
            }
            delegate: Label {
                required property string modelData
                width: ListView.view.width
                text: modelData
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.family: "monospace"
            }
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
