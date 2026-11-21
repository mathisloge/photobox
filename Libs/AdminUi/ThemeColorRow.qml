// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Dialogs
import QtQuick.Layouts

// One colour of the event's look, shown as a swatch and picked with Qt's colour dialog.
RowLayout {
    id: row

    required property string label
    required property color value
    // The colour holds an edit that is not saved yet.
    property bool changed: false

    signal picked(color value)

    spacing: 12
    // The dialog lies on the window's overlay, so it would stay open over the guests once the menu closes.
    onVisibleChanged: {
        if (!visible)
            dialog.close();
    }

    FieldLabel {
        objectName: "colorLabel"
        Layout.fillWidth: true
        text: row.label
        changed: row.changed
    }
    // The label names the colour's use, and the swatch alone tells a screen reader nothing.
    Rectangle {
        objectName: "swatch"
        Layout.preferredWidth: 56
        Layout.preferredHeight: 56
        radius: 28
        color: row.value
        border.width: 1
        Accessible.ignored: true
    }
    Button {
        objectName: "pickColor"
        text: qsTr("Farbe wählen …")
        onClicked: {
            dialog.selectedColor = row.value;
            dialog.open();
        }
    }

    ColorDialog {
        id: dialog
        objectName: "colorDialog"
        // The box has no native dialog, so the desktop shows the same Qt Quick one as the box does.
        options: ColorDialog.DontUseNativeDialog
        // Qt 6.12 shows a Qt Quick dialog in a window of its own. Inside the menu it stays over it.
        popupType: QQC.Popup.Item
        onAccepted: row.picked(dialog.selectedColor)
    }
}
