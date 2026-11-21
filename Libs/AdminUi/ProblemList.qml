// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// Every problem, also those of fields no page shows, so a refused Apply always says why.
// A long list scrolls, so what lies below it stays on the screen.
ScrollView {
    id: list

    required property var problems

    // Says where a problem belongs, so one that no page shows next to its field is still understood.
    function describe(problem) {
        let where = problem.file;
        if (problem.line > 0)
            where = "%1:%2".arg(where).arg(problem.line);
        if (problem.field !== "")
            where = where === "" ? problem.field : "%1 %2".arg(where).arg(problem.field);
        return where === "" ? problem.message : qsTr("%1: %2", "where a problem is, and what it is").arg(where).arg(problem.message);
    }

    visible: list.problems.length > 0
    // A page takes the width it is given. Its implicit width would loop with the scroll bar's room.
    implicitWidth: 0
    contentWidth: availableWidth
    // The style draws its scroll bars even when all fits. The lines wrap, so they never run sideways.
    ScrollBar.horizontal.visible: false
    ScrollBar.vertical.visible: list.contentHeight > list.availableHeight

    ColumnLayout {
        width: list.availableWidth

        Repeater {
            model: list.problems
            // The texts come from files, which must not be read as markup.
            delegate: Label {
                required property var modelData
                objectName: "problem"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: list.describe(modelData)
                StyleVariation.variations: ["danger"]
            }
        }
    }
}
