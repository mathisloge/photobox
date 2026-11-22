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
        property bool waitingForGuests: false
        property var problems: []
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property var fieldProblems: ({})
        property url stickFolder: "file:///media"
        property bool importing: false
        property string currentEvent: "fest"
        property bool unlocked: true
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
            // A list of buzzer ids stays a list, as the real model's role does.
            dynamicRoles: true

            property QtObject listSection: QtObject {
                property string label: "Sessions"
                property bool changed: false
                property bool busy: false
                property bool saving: false
                property bool waitsForGuests: true
                property var changedFields: []
                property var problems: []
                property var fieldProblems: ({})
                function apply() {}
                function discard() {}
            }
            property QtObject sessionSection: QtObject {
                property string sessionId: ""
                property string label: "Session"
                property bool changed: false
                property bool busy: false
                property bool saving: false
                property bool waitsForGuests: true
                property var changedFields: []
                property var problems: []
                property var fieldProblems: ({})
                function apply() {}
                function discard() {}
            }

            function session(id, name) {
                return { sessionId: id, name: name, color: "#c2185b", printMode: 1, maxCopies: 3, isCollage: false, templateFile: "", triggers: [], slots: [], availableSlots: [], captureMode: 0 };
            }
            // The real model adds a draft row and answers with its id.
            function add() {
                append(session("session-1", "Neue Session"));
                return "session-1";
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

    // Stands in for the menu. It counts the guarded ways out and lets them go unless the test holds them.
    QtObject {
        id: stubMenu
        property int guards: 0
        property bool allows: true
        function guard(action) {
            guards += 1;
            if (allows)
                action();
        }
    }

    Component {
        id: pageComponent
        SessionsPage {
            width: 900
            height: 600
            admin: stubAdmin
            menu: stubMenu
        }
    }

    function init() {
        stubAdmin.fieldProblems = {};
        stubAdmin.problems = [];
        stubAdmin.currentEvent = "fest";
        stubAdmin.unlocked = true;
        stubAdmin.importing = false;
        stubAdmin.waitingForGuests = false;
        stubAdmin.sessions.listSection.saving = false;
        stubAdmin.box.buzzerIds = ["buzzer-1", "buzzer-2"];
        stubAdmin.sessions.sessionSection.sessionId = "";
        stubAdmin.sessions.clear();
        stubAdmin.sessions.append(stubAdmin.sessions.session("single", "Einzelfoto"));
        stubAdmin.sessions.append(stubAdmin.sessions.session("collage", "Collage"));
        stubMenu.guards = 0;
        stubMenu.allows = true;
    }

    // The list applies model changes on its next polish, so the test waits for it before it asks for a card.
    function card(list, row) {
        waitForItemPolished(list);
        tryVerify(() => list.itemAtIndex(row) !== null);
        return list.itemAtIndex(row);
    }

    function cardChild(list, row, name) {
        const found = findChild(card(list, row), name);
        verify(!!found, name + " exists");
        return found;
    }

    function shownList(page) {
        const list = findChild(page, "sessionList");
        tryCompare(list, "visible", true);
        tryCompare(list, "count", stubAdmin.sessions.count);
        return list;
    }

    function test_each_session_is_a_card() {
        stubAdmin.sessions.setProperty(1, "isCollage", true);
        stubAdmin.sessions.setProperty(1, "printMode", 2);
        stubAdmin.sessions.setProperty(0, "printMode", 0);
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        compare(card(list, 0).objectName, "sessionCard");
        compare(cardChild(list, 0, "cardName").text, "Einzelfoto");
        compare(cardChild(list, 0, "printMode").text, "Kein Druck");
        compare(cardChild(list, 0, "collageTag").visible, false);
        compare(cardChild(list, 1, "cardName").text, "Collage");
        compare(cardChild(list, 1, "printMode").text, "Immer");
        compare(cardChild(list, 1, "collageTag").visible, true);
        compare(cardChild(list, 1, "collageTag").text, "Collage");
        compare(cardChild(list, 0, "colourDot").color, Qt.color("#c2185b"));
        compare(findChild(card(list, 0), "missingBuzzer"), null);
        compare(cardChild(list, 0, "problemMark").visible, false);
        compare(findChild(page, "addSession").text, "Session hinzufügen");
    }

    // A new session goes straight to its own page with the defaults, and that page's bar saves it.
    function test_adding_a_session_opens_its_page() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        mouseClick(findChild(page, "addSession"));
        compare(stubMenu.guards, 1);
        compare(page.openedSession, "session-1");
        compare(stubAdmin.sessions.sessionSection.sessionId, "session-1");
        compare(page.section, stubAdmin.sessions.sessionSection);
        tryCompare(list, "visible", false);
        const sessionPage = findChild(page, "sessionPage");
        verify(!!sessionPage, "Object exists");
        tryCompare(sessionPage, "visible", true);
        compare(findChild(sessionPage, "sessionName").text, "Neue Session");
        compare(findChild(page, "saveBar").active, true);
    }

    function test_down_and_up_move_a_session() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        compare(cardChild(list, 0, "moveUp").enabled, false);
        mouseClick(cardChild(list, 0, "moveDown"));
        tryCompare(stubAdmin.sessions.get(0), "sessionId", "collage");
        compare(cardChild(list, 1, "moveDown").enabled, false);
        mouseClick(cardChild(list, 1, "moveUp"));
        tryCompare(stubAdmin.sessions.get(0), "sessionId", "single");
        // Moving stays on the list.
        compare(page.openedSession, "");
    }

    // The removal is saved at once, so it asks first.
    function test_remove_asks_then_drops_a_session_but_never_the_last() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        const dialog = findChild(page, "removeSessionDialog");
        mouseClick(cardChild(list, 0, "removeSession"));
        tryVerify(() => dialog.opened);
        compare(findChild(dialog, "removeSessionText").text, "Session „Einzelfoto“ wird mit allen ihren Einstellungen aus dem Event entfernt.");
        compare(dialog.font.pixelSize, 20);
        mouseClick(findChild(dialog, "removeSessionCancel"));
        tryVerify(() => !dialog.visible);
        compare(list.count, 2);
        mouseClick(cardChild(list, 0, "removeSession"));
        tryVerify(() => dialog.opened);
        mouseClick(findChild(dialog, "removeSessionConfirm"));
        tryCompare(list, "count", 1);
        compare(stubAdmin.sessions.get(0).sessionId, "collage");
        compare(cardChild(list, 0, "removeSession").enabled, false);
        compare(page.openedSession, "");
    }

    function test_a_card_opens_its_session_page_through_the_guard() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        stubMenu.allows = false;
        mouseClick(card(list, 1));
        compare(stubMenu.guards, 1);
        compare(page.openedSession, "");
        stubMenu.allows = true;
        mouseClick(card(list, 1));
        compare(stubMenu.guards, 2);
        compare(page.openedSession, "collage");
        tryCompare(list, "visible", false);
        const sessionPage = findChild(page, "sessionPage");
        verify(!!sessionPage, "Object exists");
        tryCompare(sessionPage, "visible", true);
        compare(findChild(sessionPage, "sessionName").text, "Collage");
    }

    function test_the_back_button_is_guarded() {
        const page = createTemporaryObject(pageComponent, testCase);
        shownList(page);
        page.openSession("single");
        const back = findChild(page, "backToSessions");
        verify(!!back, "Object exists");
        compare(back.text, "Zurück zu den Sessions");
        tryCompare(back, "visible", true);
        stubMenu.guards = 0;
        stubMenu.allows = false;
        mouseClick(back);
        compare(stubMenu.guards, 1);
        compare(page.openedSession, "single");
        stubMenu.allows = true;
        mouseClick(back);
        compare(page.openedSession, "");
        shownList(page);
    }

    function test_the_list_and_the_session_page_bring_their_sections() {
        const page = createTemporaryObject(pageComponent, testCase);
        shownList(page);
        compare(page.claims, ["sessions"]);
        compare(page.scrolls, false);
        compare(page.section, stubAdmin.sessions.listSection);
        // The list saves every change at once, so it shows no save bar.
        compare(page.savesAtOnce, true);
        compare(findChild(page, "saveBar").active, false);
        page.openSession("collage");
        compare(page.section, stubAdmin.sessions.sessionSection);
        compare(findChild(page, "saveBar").active, true);
        compare(stubAdmin.sessions.sessionSection.sessionId, "collage");
        // The rail still marks every session's problem on the page.
        compare(page.claims, ["sessions"]);
        page.closeSession();
        compare(page.section, stubAdmin.sessions.listSection);
        compare(stubAdmin.sessions.sessionSection.sessionId, "");
    }

    function test_a_missing_buzzer_shows_on_its_card() {
        stubAdmin.box.buzzerIds = [];
        stubAdmin.sessions.setProperty(0, "triggers", ["buzzer-9"]);
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        const missing = cardChild(list, 0, "missingBuzzer");
        compare(missing.text, "Buzzer „buzzer-9“ fehlt");
        compare(missing.visible, true);
        compare(findChild(card(list, 1), "missingBuzzer"), null);
        // A buzzer the box knows is not missing.
        stubAdmin.box.buzzerIds = ["buzzer-9"];
        tryCompare(card(list, 0), "missingBuzzers", []);
    }

    function test_a_problem_marks_its_card() {
        stubAdmin.problems = [{ file: "events/fest/event.json", line: 0, field: "sessions[1].name", message: "must not be empty" }];
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        compare(cardChild(list, 0, "problemMark").visible, false);
        compare(cardChild(list, 1, "problemMark").visible, true);
    }

    // Another event or a discard may take the session away, and the page must not show what is gone.
    function test_a_session_that_is_gone_closes_its_page() {
        stubAdmin.sessions.append(stubAdmin.sessions.session("a", "A"));
        const page = createTemporaryObject(pageComponent, testCase);
        const list = shownList(page);
        page.openSession("a");
        compare(page.openedSession, "a");
        tryCompare(list, "visible", false);
        stubAdmin.sessions.remove(2);
        tryCompare(page, "openedSession", "");
        compare(page.section, stubAdmin.sessions.listSection);
        compare(stubAdmin.sessions.sessionSection.sessionId, "");
        shownList(page);
        compare(findChild(page, "sessionPage"), null);
    }

    function test_another_event_closes_the_session_page() {
        const page = createTemporaryObject(pageComponent, testCase);
        shownList(page);
        page.openSession("single");
        compare(page.openedSession, "single");
        stubAdmin.currentEvent = "hochzeit";
        compare(page.openedSession, "");
        shownList(page);
    }

    function test_a_session_that_is_not_there_does_not_open() {
        const page = createTemporaryObject(pageComponent, testCase);
        shownList(page);
        page.openSession("gone");
        compare(page.openedSession, "");
        compare(page.section, stubAdmin.sessions.listSection);
    }

    // The next person starts on the list, not on the session the last one left open.
    function test_the_lock_goes_back_to_the_list() {
        const page = createTemporaryObject(pageComponent, testCase);
        shownList(page);
        page.openSession("single");
        compare(page.openedSession, "single");
        stubAdmin.unlocked = false;
        compare(page.openedSession, "");
        compare(stubAdmin.sessions.sessionSection.sessionId, "");
        shownList(page);
    }

    // A template being copied lands on the session's page, so its way back waits.
    function test_the_way_back_rests_while_a_template_is_copied() {
        const page = createTemporaryObject(pageComponent, testCase);
        shownList(page);
        page.openSession("single");
        const back = findChild(page, "backToSessions");
        tryCompare(back, "visible", true);
        compare(back.enabled, true);
        stubAdmin.importing = true;
        compare(back.enabled, false);
        mouseClick(back);
        compare(page.openedSession, "single");
    }

    // The list has no save bar, so its own waiting save says so on the page.
    function test_a_list_save_that_waits_for_the_guests_says_so() {
        const page = createTemporaryObject(pageComponent, testCase);
        shownList(page);
        const note = findChild(page, "waitingNote");
        verify(!!note, "Object exists");
        compare(note.visible, false);
        stubAdmin.waitingForGuests = true;
        compare(note.visible, false);
        stubAdmin.sessions.listSection.saving = true;
        compare(note.visible, true);
        compare(note.text, "Wartet, bis die Gäste fertig sind …");
        // A session's page has its bar, which says it there.
        page.openSession("single");
        compare(note.visible, false);
    }
}
