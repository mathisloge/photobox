// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Dialogs

// Picks a file with Qt's file dialog and hands it to the admin, which copies it into the box.
Button {
    id: button

    required property var admin
    // 0 for a collage template, 1 for a certificate, 2 for a font, as AdminViewModel.importFile() takes it.
    property int place: 0
    property list<string> nameFilters
    // The admin answers every page the same way, so each button only listens for the file it asked for.
    property bool copying: false

    // Where the copy lies, relative to the place's base folder.
    signal copied(string relativePath)
    signal copyFailed(string message)

    text: qsTr("Datei wählen …")
    // The admin copies one file at a time, and its answer does not say whose file it was.
    enabled: !admin.importing
    onClicked: dialog.open()
    // The dialog lies on the window's overlay, so it would stay open over the guests once the menu closes.
    onVisibleChanged: {
        if (!visible)
            dialog.close();
    }

    FileDialog {
        id: dialog
        objectName: "fileDialog"
        // The box has no native dialog, so the desktop shows the same Qt Quick one as the box does.
        options: FileDialog.DontUseNativeDialog
        // Qt 6.12 shows a Qt Quick dialog in a window of its own. Inside the menu it stays over it.
        popupType: QQC.Popup.Item
        // The folder the system mounts USB sticks in.
        currentFolder: button.admin.stickFolder
        nameFilters: button.nameFilters
        onAccepted: {
            button.copying = true;
            button.admin.importFile(dialog.selectedFile, button.place);
        }
    }

    Connections {
        target: button.admin
        enabled: button.copying
        function onImported(relative_path, place) {
            button.copying = false;
            button.copied(relative_path);
        }
        function onImportFailed(message) {
            button.copying = false;
            button.copyFailed(message);
        }
    }
}
