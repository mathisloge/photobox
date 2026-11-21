// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC

// Asks before a storage target goes, because what still waits for it is not sent any more, in any event.
Dialog {
    // The row to remove once the admin agrees.
    property int row: -1

    parent: QQC.Overlay.overlay
    anchors.centerIn: parent
    // The text wraps on a small screen, so the buttons stay on it.
    width: Math.min(implicitWidth, (parent?.width ?? implicitWidth) - 32)
    modal: true
    // It lies on the window's overlay, outside the menu that sets the size.
    font.pixelSize: 20
    title: qsTr("Ziel entfernen")
    standardButtons: Dialog.Ok | Dialog.Cancel

    Label {
        wrapMode: Text.Wrap
        text: qsTr("Fotos, die in irgendeinem Event noch auf dieses Ziel warten, werden nicht mehr gesendet. Auf der Box bleiben sie.")
    }
}
