// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// One colour of the event's look, shown as a swatch and picked with Qt's colour dialog.
RowLayout {
    id: row

    required property string label
    required property color value

    signal picked(color value)

    spacing: 12
    // The dialog lies on the window's overlay, so it would stay open over the guests once the menu closes.
    onVisibleChanged: {
        if (!visible)
            dialog.close();
    }

    Label {
        Layout.fillWidth: true
        text: row.label
    }
    // The button next to it names the colour's use, and the swatch alone tells a screen reader nothing.
    Rectangle {
        objectName: "swatch"
        Layout.preferredWidth: 48
        Layout.preferredHeight: 48
        radius: 24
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
        onAccepted: row.picked(dialog.selectedColor)
    }
}
