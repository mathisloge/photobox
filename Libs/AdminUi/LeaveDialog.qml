// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import QtQuick.Layouts

// Asks what becomes of a page's unsaved edits before the menu leaves it, so at most one page holds any.
Dialog {
    id: dialog

    required property var admin
    // The section's label, such as "Drucker".
    property string label

    // 0 stays on the page, 1 discards the edits, 2 saves them.
    signal answered(int answer)

    function answer(choice) {
        dialog.close();
        dialog.answered(choice);
    }

    parent: QQC.Overlay.overlay
    anchors.centerIn: parent
    // The question wraps on a small screen, so the buttons stay on it.
    width: Math.min(implicitWidth, (parent?.width ?? implicitWidth) - 32)
    modal: true
    closePolicy: Popup.NoAutoClose
    // It lies on the window's overlay, outside the menu that sets the size.
    font.pixelSize: 20

    ColumnLayout {
        anchors.fill: parent
        spacing: 24

        // The label is the page's title or a session's name, which is no markup.
        Label {
            objectName: "leaveQuestion"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            font.pixelSize: 24
            text: qsTr("Änderungen an %1 übernehmen?").arg(dialog.label)
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 12

            Button {
                objectName: "leaveBack"
                text: qsTr("Zurück")
                onClicked: dialog.answer(0)
            }
            // Neither can act while a change runs, so both wait for it.
            Button {
                objectName: "leaveDiscard"
                text: qsTr("Verwerfen")
                enabled: !dialog.admin.busy
                onClicked: dialog.answer(1)
            }
            Button {
                objectName: "leaveApply"
                text: qsTr("Übernehmen")
                enabled: !dialog.admin.busy
                StyleVariation.variations: ["primary"]
                onClicked: dialog.answer(2)
            }
        }
    }
}
