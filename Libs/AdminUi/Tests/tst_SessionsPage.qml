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

    // Stands in for the admin view model, with the roles and calls of its session model.
    QtObject {
        id: stubAdmin
        property var problems: []
        property var fieldProblems: ({})
        property ListModel sessions: ListModel {
            function session(id, name) {
                return { sessionId: id, name: name, color: "#c2185b", printMode: 1, maxCopies: 3, isCollage: false, templateFile: "" };
            }
            function add() {
                append(session("session-1", "Neue Session"));
            }
            // The real model moves one row from one place to another.
            function move(from, to) {
                const row = get(from);
                const copy = session(row.sessionId, row.name);
                copy.isCollage = row.isCollage;
                copy.templateFile = row.templateFile;
                remove(from);
                insert(to, copy);
            }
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

    function init() {
        stubAdmin.fieldProblems = {};
        stubAdmin.sessions.clear();
        stubAdmin.sessions.append(stubAdmin.sessions.session("single", "Einzelfoto"));
        stubAdmin.sessions.append(stubAdmin.sessions.session("collage", "Collage"));
    }

    // The list applies model changes on its next polish, so the test waits for it before it asks for a row.
    function rowButton(list, row, name) {
        waitForItemPolished(list);
        tryVerify(() => list.itemAtIndex(row) !== null);
        const button = findChild(list.itemAtIndex(row), name);
        verify(!!button, "Object exists");
        return button;
    }

    function test_rows_follow_the_model_and_add_asks_for_one() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 2);
        mouseClick(findChild(page, "addSession"));
        tryCompare(list, "count", 3);
    }

    function test_down_and_up_move_a_session() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 2);
        mouseClick(rowButton(list, 0, "moveDown"));
        tryCompare(stubAdmin.sessions.get(0), "sessionId", "collage");
        mouseClick(rowButton(list, 1, "moveUp"));
        tryCompare(stubAdmin.sessions.get(0), "sessionId", "single");
    }

    function test_remove_drops_a_session_but_never_the_last() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 2);
        mouseClick(rowButton(list, 0, "removeSession"));
        tryCompare(list, "count", 1);
        compare(stubAdmin.sessions.get(0).sessionId, "collage");
        compare(rowButton(list, 0, "removeSession").enabled, false);
    }

    // A long template name gives way, so the buttons after it stay on the page.
    function test_a_long_collage_name_leaves_the_buttons_on_the_page() {
        stubAdmin.sessions.setProperty(0, "isCollage", true);
        stubAdmin.sessions.setProperty(0, "templateFile", "a-very-long-collage-template-name-for-the-wedding-of-two-people.svg");
        stubAdmin.fieldProblems = { "sessions[0].max_copies": "must be at most 10" };
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 2);
        const remove = rowButton(list, 0, "removeSession");
        const right = remove.mapToItem(page, remove.width, 0).x;
        verify(right <= page.width);
        // The copies problem has a line of its own below the row, so it takes no room from the buttons.
        const problem = findChild(list.itemAtIndex(0), "copiesProblem");
        verify(!!problem, "Object exists");
        compare(problem.text, "must be at most 10");
        verify(problem.mapToItem(page, 0, 0).y > remove.mapToItem(page, 0, remove.height).y);
    }
}
