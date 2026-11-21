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
    name: "EventPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model with two events.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property bool waitingForGuests: false
        property var problems: []
        property bool replaceBroken: false
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property var fieldProblems: ({})
        property string newEventProblem: ""
        property string newEventNameProblem: ""
        property bool boxBroken: false
        property bool eventBroken: false
        property bool unlocked: true
        property int touches: 0
        property QtObject event: QtObject {
            property string name: "Hochzeit"
            property string date: "2026-11-14"
            property QtObject detailsSection: QtObject {
                property string label: "Event"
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
        }
        property var events: [{ id: "a", name: "Fest", date: "" }, { id: "b", name: "Hochzeit", date: "2026-11-14" }]
        property string currentEvent: "a"
        property string switchedTo: ""
        property var createdWith: null
        function switchEvent(id) {
            switchedTo = id;
        }
        function createEvent(name, date) {
            createdWith = { name: name, date: date };
        }
        function touch() {
            touches += 1;
        }
    }

    // Stands in for the overlay. It keeps what leaving the page would do, until the test runs it.
    QtObject {
        id: stubMenu
        property var kept: null
        function guard(action) {
            kept = action;
        }
    }

    Component {
        id: pageComponent
        EventPage {
            width: 900
            height: 700
            admin: stubAdmin
            menu: stubMenu
        }
    }

    function init() {
        stubAdmin.busy = false;
        stubAdmin.waitingForGuests = false;
        stubAdmin.currentEvent = "a";
        stubAdmin.fieldProblems = {};
        stubAdmin.newEventProblem = "";
        stubAdmin.newEventNameProblem = "";
        stubAdmin.problems = [];
        stubAdmin.boxBroken = false;
        stubAdmin.eventBroken = false;
        stubAdmin.unlocked = true;
        stubAdmin.replaceBroken = false;
        stubAdmin.switchedTo = "";
        stubAdmin.createdWith = null;
        stubAdmin.event.detailsSection.changedFields = [];
        stubMenu.kept = null;
    }

    function openList(page) {
        mouseClick(findChild(page, "otherEvent"));
        const list = findChild(page, "eventList");
        verify(!!list, "event list");
        tryCompare(list, "opened", true);
        return list;
    }

    // The list's delegates are laid out after it opened, and a press before that misses them.
    function eventEntry(list, id) {
        let entry = null;
        tryVerify(() => {
            entry = findChild(list.contentItem, "event-" + id);
            return entry !== null && entry.width > 0;
        });
        return entry;
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        compare(page.section, stubAdmin.event.detailsSection);
        compare(page.title, "Event");
        compare(page.group, "Vorbereitung");
        compare(page.claims, ["name", "date", "current_event"]);
        compare(findChild(page, "otherEvent").text, "Anderes Event …");
        const label = findChild(page, "dateLabel");
        compare(label.changed, false);
        stubAdmin.event.detailsSection.changedFields = ["date"];
        compare(label.changed, true);
        compare(findChild(page, "nameLabel").changed, false);
    }

    function test_other_event_opens_the_full_screen_list() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        compare(list.visible, true);
        compare(list.width, testCase.Window.width);
        compare(list.height, testCase.Window.height);
    }

    function test_switching_goes_through_the_guard() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        mouseClick(eventEntry(list, "b"));
        compare(stubAdmin.switchedTo, "");
        verify(stubMenu.kept !== null, "the menu keeps the switch");
        stubMenu.kept();
        compare(stubAdmin.switchedTo, "b");
    }

    function test_creating_goes_through_the_guard() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        const create = findChild(list.contentItem, "createEvent");
        compare(create.text, "Anlegen");
        compare(create.enabled, false);
        findChild(list.contentItem, "newEventName").text = "Taufe";
        findChild(list.contentItem, "newEventDate").text = "2026-12-24";
        compare(create.enabled, true);
        mouseClick(create);
        compare(stubAdmin.createdWith, null);
        verify(stubMenu.kept !== null, "the menu keeps the create");
        stubMenu.kept();
        compare(stubAdmin.createdWith, { name: "Taufe", date: "2026-12-24" });
    }

    function test_the_list_marks_the_running_event() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        const running = eventEntry(list, "a");
        const mark = findChild(running, "runningMark");
        compare(mark.visible, true);
        compare(mark.text, "läuft");
        compare(findChild(eventEntry(list, "b"), "runningMark").visible, false);
        mouseClick(running);
        compare(stubMenu.kept, null);
        compare(stubAdmin.switchedTo, "");
    }

    function test_each_field_shows_its_own_problem() {
        stubAdmin.fieldProblems = { name: "must not be empty" };
        const page = createTemporaryObject(pageComponent, testCase);
        const name = findChild(page, "nameProblem");
        const date = findChild(page, "dateProblem");
        compare(name.text, "must not be empty");
        compare(name.visible, true);
        compare(date.visible, false);
        stubAdmin.fieldProblems = { date: "must be a date like 2026-11-14" };
        compare(name.visible, false);
        compare(date.text, "must be a date like 2026-11-14");
    }

    function test_a_wrong_new_date_shows_under_the_new_date() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        stubAdmin.newEventProblem = "x";
        const problem = findChild(list.contentItem, "newEventDateProblem");
        compare(problem.text, "x");
        compare(problem.visible, true);
        compare(findChild(page, "dateProblem").text, "");
    }

    function test_a_wrong_new_name_shows_under_the_new_name() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        stubAdmin.newEventNameProblem = "must be valid UTF-8 text";
        const problem = findChild(list.contentItem, "newEventNameProblem");
        compare(problem.text, "must be valid UTF-8 text");
        compare(problem.visible, true);
        compare(findChild(page, "nameProblem").text, "");
    }

    // The list covers the page, so a refused switch must say why inside it.
    function test_the_list_shows_the_event_s_problems() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        const problems = findChild(list.contentItem, "listProblems");
        compare(problems.visible, false);
        stubAdmin.problems = [{ file: "box.json", line: 0, field: "current_event", message: "x" },
                              { file: "box.json", line: 0, field: "countdown", message: "not the event's" }];
        compare(problems.visible, true);
        const texts = [];
        for (const label of findChildren(problems, "problem"))
            texts.push(label.text);
        compare(texts, ["box.json current_event: x"]);
    }

    // The tick lies in the top bar, which the list covers.
    function test_the_list_offers_to_replace_a_broken_file() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        const banner = findChild(list.contentItem, "listBrokenBanner");
        compare(banner.visible, false);
        stubAdmin.eventBroken = true;
        compare(banner.visible, true);
        const tick = findChild(banner, "replaceBroken");
        mouseClick(tick);
        compare(stubAdmin.replaceBroken, true);
    }

    function findChildren(item, name) {
        const found = [];
        const visit = child => {
            if (child.objectName === name)
                found.push(child);
            for (let i = 0; i < child.children.length; ++i)
                visit(child.children[i]);
        };
        visit(item);
        return found;
    }

    function test_the_list_rests_while_a_change_runs() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        findChild(list.contentItem, "newEventName").text = "Taufe";
        const entry = eventEntry(list, "b");
        const create = findChild(list.contentItem, "createEvent");
        compare(entry.enabled, true);
        compare(create.enabled, true);
        stubAdmin.busy = true;
        compare(entry.enabled, false);
        compare(create.enabled, false);
        // The list covers the top bar, so it says itself why it rests.
        const note = findChild(list.contentItem, "listWaitingNote");
        compare(note.visible, false);
        stubAdmin.waitingForGuests = true;
        compare(note.visible, true);
        compare(note.text, "Wartet, bis die Gäste fertig sind …");
    }

    function test_the_list_closes_once_the_event_changed() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        const name = findChild(list.contentItem, "newEventName");
        name.text = "Taufe";
        stubAdmin.currentEvent = "b";
        tryCompare(list, "opened", false);
        compare(name.text, "");
    }

    // The list lies on the window's overlay, so it would stay open over the guests once the menu closes.
    function test_the_list_goes_with_the_menu() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        page.visible = false;
        tryCompare(list, "visible", false);
    }

    // The list lies outside the menu that counts the touches, so it counts its own.
    function test_a_press_in_the_list_keeps_the_menu_open() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        const touches = stubAdmin.touches;
        mouseClick(findChild(list.contentItem, "newEventName"));
        verify(stubAdmin.touches > touches);
    }

    // The next person must not find what the last one typed for a new event.
    function test_the_lock_clears_the_new_event() {
        const page = createTemporaryObject(pageComponent, testCase);
        const list = openList(page);
        const name = findChild(list.contentItem, "newEventName");
        const date = findChild(list.contentItem, "newEventDate");
        name.text = "Taufe";
        date.text = "2026-12-24";
        stubAdmin.unlocked = false;
        compare(name.text, "");
        compare(date.text, "");
    }
}
