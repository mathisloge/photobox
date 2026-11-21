// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// Warns before a buzzer goes that sessions still pick. They keep the pick and show it as missing.
Dialog {
    id: dialog

    // The names of the sessions that use the buzzer.
    property var users: []

    // The admin agreed to remove the buzzer.
    signal confirmed

    // Each name in quotes, so a name with a comma stays readable.
    readonly property string quotedNames: dialog.users.map(name => qsTr("„%1“").arg(name)).join(", ")

    parent: QQC.Overlay.overlay
    anchors.centerIn: parent
    // The text wraps on a small screen, so the buttons stay on it.
    width: Math.min(implicitWidth, (parent?.width ?? implicitWidth) - 32)
    modal: true
    // It lies on the window's overlay, outside the menu that sets the size.
    font.pixelSize: 20
    title: qsTr("Buzzer entfernen")

    ColumnLayout {
        anchors.fill: parent
        spacing: 24

        // Session names are no markup.
        Label {
            objectName: "removeBuzzerText"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: dialog.users.length === 1 ? qsTr("Session „%1“ nutzt diesen Buzzer. Sie zeigt ihn danach als fehlend, bis er auf ihrer Seite ersetzt oder entfernt wird.").arg(dialog.users[0]) : qsTr("Die Sessions %1 nutzen diesen Buzzer. Sie zeigen ihn danach als fehlend, bis er auf ihren Seiten ersetzt oder entfernt wird.").arg(dialog.quotedNames)
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 12

            Button {
                objectName: "removeBuzzerCancel"
                text: qsTr("Abbrechen")
                onClicked: dialog.close()
            }
            Button {
                objectName: "removeBuzzerConfirm"
                text: qsTr("Entfernen")
                StyleVariation.variations: ["danger"]
                onClicked: {
                    dialog.close();
                    dialog.confirmed();
                }
            }
        }
    }
}
