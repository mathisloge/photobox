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
    id: page

    required property var admin
    // The overlay, for guard() and askNewPin().
    property var menu: null
    property string title
    // The rail's group, "Am Abend" or "Vorbereitung".
    property string group
    // The part of the settings the page saves, once it has one.
    property var section: null
    // The DeviceKind numbers whose Error puts a red dot on the page.
    property list<int> deviceKinds: []
    // The settings fields the page answers for. A claim covers its field and whatever follows it after "." or "[".
    property list<string> claims: []
    // A page with its own list view fills the height instead of scrolling as a whole.
    property bool scrolls: true
    // A change ends by loading the saved values again, so an editing page holds still while one runs.
    property bool editing: true
    property bool deviceAlarm: page.deviceKinds.some(kind => page.admin.status.errorKinds.includes(kind))
    // Built once per change of the problems, because the rail and the page's list both read it.
    readonly property var claimedProblems: page.admin.problems.filter(problem => page.claimsField(problem.field))
    readonly property bool fieldAlarm: page.claimedProblems.length > 0
    default property alias content: column.data

    function claimsField(field) {
        return page.claims.some(claim => field === claim || field.startsWith(claim + ".") || field.startsWith(claim + "["));
    }

    function problem(field) {
        return page.admin.fieldProblems[field] ?? "";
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
            problems: page.claimedProblems
        }

        Flickable {
            id: flick
            objectName: "pageFlickable"
            Layout.fillWidth: true
            Layout.fillHeight: true
            interactive: page.scrolls
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: page.scrolls ? column.implicitHeight + 32 : height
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
                height: page.scrolls ? implicitHeight : flick.height - 32
                spacing: 12
                enabled: !(page.editing && page.admin.busy)
            }
        }
    }
}
