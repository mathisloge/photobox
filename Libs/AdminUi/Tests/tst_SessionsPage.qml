// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Admin

TestCase {
    id: testCase
    name: "SessionsPage"
    when: windowShown
    visible: true
    width: 900
    height: 600

    // Stands in for the admin view model, with the roles of its session model.
    QtObject {
        id: stubAdmin
        property var problems: []
        property ListModel sessions: ListModel {
            function add() {
                append({ sessionId: "session-1", name: "Neue Session", color: "#c2185b", printMode: 1, maxCopies: 3, isCollage: false, templateFile: "" });
            }

            ListElement {
                sessionId: "single"
                name: "Einzelfoto"
                color: "#c2185b"
                printMode: 1
                maxCopies: 3
                isCollage: false
                templateFile: ""
            }
        }
        function problemFor(field) {
            return "";
        }
    }

    Component {
        id: pageComponent
        SessionsPage {
            width: 900
            height: 600
            admin: stubAdmin
        }
    }

    function test_rows_follow_the_model_and_add_asks_for_one() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 1);
        mouseClick(findChild(page, "addSession"));
        tryCompare(list, "count", 2);
    }
}
