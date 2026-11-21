// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// A broken file is kept until the admin allows replacing it on the next save of that file.
// It shows wherever a refused save must be fixable, such as in the top bar and in the event list over it.
RowLayout {
    id: banner

    required property var admin

    visible: banner.admin.boxBroken || banner.admin.eventBroken
    spacing: 16

    Label {
        visible: banner.admin.boxBroken
        text: qsTr("box.json konnte nicht gelesen werden")
        StyleVariation.variations: ["danger"]
    }
    Label {
        visible: banner.admin.eventBroken
        text: qsTr("Die Datei dieses Events konnte nicht gelesen werden")
        StyleVariation.variations: ["danger"]
    }
    CheckBox {
        objectName: "replaceBroken"
        text: qsTr("Beim nächsten Speichern ersetzen")
        checked: banner.admin.replaceBroken
        onToggled: banner.admin.replaceBroken = checked
    }
}
