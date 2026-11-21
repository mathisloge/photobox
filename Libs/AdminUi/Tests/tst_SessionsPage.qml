// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Qt.labs.StyleKit
import Photobox.Admin

TestCase {
    id: testCase
    StyleKit.style: PhotoboxStyle {}
    name: "SessionsPage"
    when: windowShown
    visible: true
    width: 900
    height: 600

    // Stands in for the admin view model, with the roles and calls of its session model.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property var fieldProblems: ({})
        property url stickFolder: "file:///media"
        property bool importing: false
        signal imported(string relative_path, int place)
        signal importFailed(string message)
        function importFile(file, place) {}
        property QtObject collage: QtObject {
            property bool previewing: false
            property string session: ""
            property string preview: ""
            property string problem: ""
            function useTemplate(row, path) {}
            function readTemplateSlots(row) {}
            function previewSession(row) {}
        }
        property QtObject box: QtObject {
            property var buzzerIds: ["buzzer-1", "buzzer-2"]
        }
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

    function test_a_row_offers_a_template_and_shows_the_collages_problems() {
        stubAdmin.sessions.setProperty(1, "isCollage", true);
        stubAdmin.fieldProblems = { "sessions[1].collage.template_file": "die Vorlage", "sessions[1].collage.slots": "die Fotos" };
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 2);
        const editor = rowButton(list, 1, "collageEditor");
        compare(editor.rowIndex, 1);
        compare(findChild(editor, "templateProblem").text, "die Vorlage");
        compare(findChild(editor, "slotsProblem").text, "die Fotos");
        verify(!!findChild(editor, "pickTemplate"), "Object exists");
    }

    function test_a_sessions_buzzers_are_picked_from_the_boxs() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 2);
        const picks = rowButton(list, 1, "buzzerPicks");
        verify(!!findChild(picks, "buzzer-buzzer-1"), "Object exists");
        verify(!!findChild(picks, "buzzer-buzzer-2"), "Object exists");
        compare(findChild(picks, "buzzer-buzzer-3"), null);
    }

    // The stub's list model keeps a list as rows, which is enough for a line per trigger.
    function test_a_trigger_shows_its_problem() {
        stubAdmin.sessions.clear();
        const session = stubAdmin.sessions.session("single", "Einzelfoto");
        session.triggers = [{ trigger: "buzzer-1" }];
        stubAdmin.sessions.append(session);
        stubAdmin.fieldProblems = { "sessions[0].triggers[0]": "'buzzer-1' already starts another session" };
        const page = createTemporaryObject(pageComponent, testCase);
        const list = findChild(page, "sessionList");
        tryCompare(list, "count", 1);
        compare(rowButton(list, 0, "triggerProblem").text, "'buzzer-1' already starts another session");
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
