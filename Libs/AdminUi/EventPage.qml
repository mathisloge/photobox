// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The running event's name and date, and the way to another event or a new one.
AdminPage {
    id: page

    readonly property var event: page.admin.event

    title: qsTr("Event")
    group: qsTr("Vorbereitung")
    section: page.event.detailsSection
    claims: ["name", "date", "current_event"]

    // The list lies on the window's overlay, so it would stay open over the guests once the menu closes.
    onVisibleChanged: {
        if (!visible)
            eventList.close();
    }

    FieldLabel {
        objectName: "nameLabel"
        text: qsTr("Name")
        changed: page.isChanged("name")
    }
    TextField {
        objectName: "eventName"
        Layout.fillWidth: true
        text: page.event.name
        onTextEdited: page.event.name = text
    }
    FieldProblem {
        objectName: "nameProblem"
        Layout.fillWidth: true
        text: page.problem("name")
    }

    FieldLabel {
        objectName: "dateLabel"
        text: qsTr("Datum")
        changed: page.isChanged("date")
    }
    TextField {
        objectName: "eventDate"
        Layout.fillWidth: true
        placeholderText: "2026-11-14"
        // Every key goes to the view model, which keeps a half typed date and blocks the save until it parses.
        text: page.event.date
        onTextEdited: page.event.date = text
    }
    FieldProblem {
        objectName: "dateProblem"
        Layout.fillWidth: true
        text: page.problem("date")
    }

    Button {
        objectName: "otherEvent"
        Layout.topMargin: 16
        text: qsTr("Anderes Event …")
        onClicked: eventList.open()
    }

    EventListPopup {
        id: eventList
        objectName: "eventList"
        admin: page.admin
        menu: page.menu
        // The list covers the page and the top bar, so it shows what either would say about a refused switch.
        problems: page.claimedProblems.concat(page.menu?.unclaimedProblems ?? [])
    }
}
