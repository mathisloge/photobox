// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// One page of the admin menu. It tells the rail where it belongs and which devices and settings it answers for,
// so the rail and the top bar only ask the pages.
Item {
    id: adminPage

    required property var admin
    // The overlay, for guard() and askNewPin().
    property var menu: null
    property string title
    // The rail's group, "Am Abend" or "Vorbereitung".
    property string group
    // The part of the settings the page saves and discards on its own, with the save bar at the bottom.
    property var section: null
    // A page whose every change is saved at once, such as the session list, has no save bar. What its section's
    // last save left shows with the page's problems instead.
    property bool savesAtOnce: false
    // The DeviceKind numbers whose Error puts a red dot on the page.
    property list<int> deviceKinds: []
    // The settings fields the page answers for. A claim covers its field and whatever follows it after "." or "[".
    property list<string> claims: []
    // The claimed fields whose problems the page lists now. A page that shows one part of what it claims, such as
    // one session, narrows it.
    property list<string> shownClaims: adminPage.claims
    // A page with its own list view fills the height instead of scrolling as a whole.
    property bool scrolls: true
    // A change ends by loading the saved values again, so an editing page holds still while one runs.
    property bool editing: true
    property bool deviceAlarm: adminPage.deviceKinds.some(kind => adminPage.admin.status.errorKinds.includes(kind))
    // Built once per change of the problems, because the rail and the page's list both read it.
    readonly property var claimedProblems: adminPage.admin.problems.filter(problem => adminPage.claimsField(problem.field))
    // A save of the box also reports what is wrong with the event, which the event's pages show already.
    readonly property var ownSaveProblems: adminPage.section ? adminPage.section.problems.filter(problem => problem.field === "" || adminPage.claimsField(problem.field)) : []
    // The last save's problems count too.
    readonly property bool fieldAlarm: adminPage.claimedProblems.length > 0 || adminPage.ownSaveProblems.length > 0
    readonly property var shownProblems: adminPage.claimedProblems.filter(problem => adminPage.showsField(problem.field))
    default property alias content: column.data

    function covers(claims, field) {
        return claims.some(claim => field === claim || field.startsWith(claim + ".") || field.startsWith(claim + "["));
    }

    function claimsField(field) {
        return adminPage.covers(adminPage.claims, field);
    }

    function showsField(field) {
        return adminPage.covers(adminPage.shownClaims, field);
    }

    // The section's last save is newer than what the menu holds, so its answer comes first.
    function problem(field) {
        return (adminPage.section ? adminPage.section.fieldProblems[field] : undefined) ?? adminPage.admin.fieldProblems[field] ?? "";
    }

    function isChanged(field) {
        return adminPage.section ? adminPage.section.changedFields.includes(field) : false;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Every problem the page claims, also those of a field it shows no problem next to.
        ProblemList {
            objectName: "pageProblems"
            Layout.fillWidth: true
            Layout.maximumHeight: 160
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 16
            problems: adminPage.savesAtOnce ? adminPage.shownProblems.concat(adminPage.ownSaveProblems) : adminPage.shownProblems
        }

        Flickable {
            id: flick
            objectName: "pageFlickable"
            Layout.fillWidth: true
            Layout.fillHeight: true
            interactive: adminPage.scrolls
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: adminPage.scrolls ? column.implicitHeight + 32 : height
            // The style draws a scroll bar even when the content fits.
            ScrollBar.vertical: ScrollBar {
                visible: flick.contentHeight > flick.height
            }

            ColumnLayout {
                id: column
                objectName: "pageContent"
                x: 16
                y: 16
                width: flick.width - 32
                height: adminPage.scrolls ? implicitHeight : flick.height - 32
                spacing: 12
                enabled: !(adminPage.editing && adminPage.admin.busy)
            }
        }

        // Only a page with a section saves on its own, and one that saves at once needs no bar for it.
        Loader {
            objectName: "saveBar"
            Layout.fillWidth: true
            Layout.margins: 16
            active: adminPage.section !== null && !adminPage.savesAtOnce
            visible: active

            sourceComponent: SaveBar {
                admin: adminPage.admin
                page: adminPage
            }
        }
        // A page that saves at once has no bar, so it says here when its own save waits for the guests.
        Label {
            objectName: "waitingNote"
            Layout.fillWidth: true
            Layout.margins: 16
            visible: adminPage.savesAtOnce && (adminPage.section?.saving ?? false) && adminPage.admin.waitingForGuests
            elide: Text.ElideRight
            text: qsTr("Wartet, bis die Gäste fertig sind …")
        }
    }
}
