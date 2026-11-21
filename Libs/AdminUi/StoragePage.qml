// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The places photos are copied to besides the event folder.
ColumnLayout {
    id: page

    required property var admin
    readonly property var storage: admin.box.storage

    spacing: 12
    // The question lies on the window's overlay, so it would stay open over the guests once the menu closes.
    onVisibleChanged: {
        if (!visible)
            confirmRemove.close();
    }

    // The waiting photos change without a report, so they are read again while the page shows.
    Timer {
        objectName: "waitingTimer"
        interval: 2000
        repeat: true
        triggeredOnStart: true
        running: page.visible
        onTriggered: page.admin.refreshLog()
    }

    ScrollView {
        id: scroll
        Layout.fillWidth: true
        Layout.fillHeight: true
        // A page takes the width it is given. Its implicit width would loop with the scroll bar's room.
        implicitWidth: 0
        contentWidth: availableWidth

        ColumnLayout {
            width: scroll.availableWidth
            spacing: 24

            // A box has a few targets. Each row stays alive while it scrolls, because a copy it asked for may still run.
            Repeater {
                objectName: "targetList"
                model: page.storage

                delegate: StorageTargetRow {
                    Layout.fillWidth: true
                    admin: page.admin
                    onRemoveAsked: (row, saved) => {
                        // Only a saved target can have photos waiting.
                        if (saved) {
                            confirmRemove.row = row;
                            confirmRemove.open();
                        } else {
                            page.storage.remove(row);
                        }
                    }
                }
            }
        }
    }

    Button {
        objectName: "addTarget"
        text: qsTr("Ziel hinzufügen")
        onClicked: page.storage.add()
    }

    RemoveTargetDialog {
        id: confirmRemove
        objectName: "confirmRemove"
        onAccepted: page.storage.remove(confirmRemove.row)
    }
}
