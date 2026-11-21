// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// Asks before a session goes, because the removal is saved at once and takes the session's settings with it.
Dialog {
    id: dialog

    // The row to remove once the admin agrees, and the session's name to ask about.
    property int row: -1
    property string sessionName

    // The admin agreed to remove the session.
    signal confirmed(int row)

    parent: QQC.Overlay.overlay
    anchors.centerIn: parent
    // The text wraps on a small screen, so the buttons stay on it.
    width: Math.min(implicitWidth, (parent?.width ?? implicitWidth) - 32)
    modal: true
    title: qsTr("Session entfernen")
    // It lies on the window's overlay, outside the menu that sets the size.
    font.pixelSize: 20

    ColumnLayout {
        anchors.fill: parent
        spacing: 24

        // A session's name is no markup.
        Label {
            objectName: "removeSessionText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: qsTr("Session „%1“ wird mit allen ihren Einstellungen aus dem Event entfernt.").arg(dialog.sessionName)
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 12

            Button {
                objectName: "removeSessionCancel"
                text: qsTr("Abbrechen")
                onClicked: dialog.close()
            }
            Button {
                objectName: "removeSessionConfirm"
                text: qsTr("Entfernen")
                StyleVariation.variations: ["danger"]
                onClicked: {
                    dialog.close();
                    dialog.confirmed(dialog.row);
                }
            }
        }
    }
}
