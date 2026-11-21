// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// What concerns the box itself: whether the camera keeps the photos, and the PIN of this menu.
AdminPage {
    id: page

    readonly property var box: page.admin.box

    title: qsTr("Box")
    group: qsTr("Vorbereitung")
    section: page.box.boxSection
    claims: ["keep_photos_on_camera", "admin_pin"]

    RowLayout {
        spacing: 16

        FieldLabel {
            objectName: "keepLabel"
            text: qsTr("Fotos auf der Kamera behalten")
            changed: page.isChanged("keep_photos_on_camera")
        }
        Switch {
            objectName: "keepPhotosOnCamera"
            checked: page.box.keepPhotosOnCamera
            onToggled: page.box.keepPhotosOnCamera = checked
            Accessible.name: qsTr("Fotos auf der Kamera behalten")
        }
    }
    FieldProblem {
        objectName: "keepProblem"
        Layout.fillWidth: true
        text: page.problem("keep_photos_on_camera")
    }

    MenuSeparator {
        Layout.fillWidth: true
    }

    // The PIN is saved on its own, so this page's save bar never carries it.
    Button {
        objectName: "changePin"
        text: page.admin.pinSet ? qsTr("PIN ändern") : qsTr("PIN festlegen")
        onClicked: page.menu.askNewPin()
    }
    FieldProblem {
        objectName: "pinProblem"
        Layout.fillWidth: true
        text: page.problem("admin_pin")
    }
}
