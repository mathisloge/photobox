// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

// Picks a file with Qt's file dialog and hands it to the admin, which copies it into the box.
Button {
    id: button

    required property var admin
    // 0 for a collage template, 1 for a certificate, as AdminViewModel.importFile() takes it.
    property int place: 0
    property list<string> nameFilters

    text: qsTr("Datei wählen …")
    onClicked: dialog.open()

    FileDialog {
        id: dialog
        objectName: "fileDialog"
        // The box has no native dialog, so the desktop shows the same Qt Quick one as the box does.
        options: FileDialog.DontUseNativeDialog
        // The folder the system mounts USB sticks in.
        currentFolder: button.admin.stickFolder
        nameFilters: button.nameFilters
        onAccepted: button.admin.importFile(dialog.selectedFile, button.place)
    }
}
