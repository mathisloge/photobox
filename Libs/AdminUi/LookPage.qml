// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// How the event looks to the guests. The menu itself keeps the box's look.
AdminPage {
    // Not "page", which would read as the fields' own property of that name.
    id: lookPage

    title: qsTr("Aussehen")
    group: qsTr("Vorbereitung")
    section: lookPage.admin.event.lookSection
    claims: ["theme"]

    ThemeFields {
        objectName: "themeFields"
        Layout.fillWidth: true
        admin: lookPage.admin
        page: lookPage
        fontProblem: lookPage.problem("theme.title_font")
    }
}
