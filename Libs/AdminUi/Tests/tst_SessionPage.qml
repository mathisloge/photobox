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
    name: "SessionPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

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
        property bool unlocked: true
        property string currentEvent: "fest"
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
            height: 700
            admin: stubAdmin
            menu: stubMenu
        }
    }

    function init() {
        stubAdmin.fieldProblems = {};
        stubAdmin.problems = [];
        stubAdmin.box.buzzerIds = ["buzzer-1", "buzzer-2"];
        stubAdmin.sessions.sessionSection.sessionId = "";
        stubAdmin.sessions.sessionSection.changedFields = [];
        stubAdmin.sessions.clear();
        stubAdmin.sessions.append(stubAdmin.sessions.session("single", "Einzelfoto"));
        stubAdmin.sessions.append(stubAdmin.sessions.session("collage", "Collage"));
        stubMenu.guards = 0;
        stubMenu.allows = true;
    }

    // The Sessions page with the session's own page open, as a tap on its card leaves it.
    function openedPage(id) {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        page.openSession(id);
        let shown = null;
        // The page fills the Sessions page once its layout ran, and a press before that would miss its controls.
        tryVerify(() => {
            shown = findChild(page, "sessionPage");
            return shown !== null && shown.visible && shown.height > page.height / 2;
        });
        return shown;
    }

    function child(item, name) {
        const found = findChild(item, name);
        verify(!!found, name + " exists");
        return found;
    }

    // Collects what a test looks for in the order the items lie on the screen.
    function collect(item, wanted) {
        const found = [];
        const visit = node => {
            if (wanted(node))
                found.push(node);
            for (let i = 0; i < node.children.length; ++i)
                visit(node.children[i]);
        };
        visit(item);
        return found;
    }

    function test_the_page_has_its_headers() {
        const shown = openedPage("single");
        compare(child(shown, "generalHeader").text, "Allgemein");
        compare(child(shown, "printHeader").text, "Drucken");
        compare(child(shown, "collageHeader").text, "Collage");
        compare(child(shown, "buzzerHeader").text, "Buzzer");
    }

    function test_name_colour_print_and_copies_write_the_row() {
        const shown = openedPage("single");
        const row = stubAdmin.sessions.get(0);
        const name = child(shown, "sessionName");
        compare(name.text, "Einzelfoto");
        name.text = "Neu";
        name.textEdited();
        compare(row.name, "Neu");

        const swatches = collect(shown, node => node.objectName === "swatch");
        verify(swatches.length > 2, "the colours are offered");
        for (const swatch of swatches) {
            compare(swatch.width, 56);
            compare(swatch.height, 56);
        }
        // The chosen colour has a ring in the ink.
        compare(swatches[0].chosen, true);
        compare(swatches[0].border.color, Qt.color("#2B1D17"));
        compare(swatches[2].chosen, false);
        mouseClick(swatches[2]);
        compare(row.color, Qt.color(swatches[2].modelData));
        tryCompare(swatches[2], "chosen", true);

        const print = child(shown, "printMode");
        compare(print.currentIndex, 1);
        print.activated(2);
        compare(row.printMode, 2);

        const copies = child(shown, "maxCopies");
        compare(copies.value, 3);
        copies.value = 5;
        copies.valueModified();
        compare(row.maxCopies, 5);

        const label = child(shown, "nameLabel");
        compare(label.changed, false);
        stubAdmin.sessions.sessionSection.changedFields = ["sessions[0].name"];
        compare(label.changed, true);
    }

    function test_the_page_lists_only_its_session_s_problems() {
        stubAdmin.problems = [{ file: "", line: 0, field: "sessions[0].name", message: "eins" },
                              { file: "", line: 0, field: "sessions[1].name", message: "zwei" }];
        const shown = openedPage("collage");
        const list = findChild(testCase, "pageProblems");
        verify(!!list, "Object exists");
        const texts = collect(list, node => node.objectName === "problem").map(label => label.text);
        compare(texts, ["sessions[1].name: zwei"]);
    }

    function test_a_row_offers_a_template_and_shows_the_collages_problems() {
        stubAdmin.sessions.setProperty(1, "isCollage", true);
        stubAdmin.fieldProblems = { "sessions[1].collage.template_file": "die Vorlage", "sessions[1].collage.slots": "die Fotos" };
        const shown = openedPage("collage");
        const editor = child(shown, "collageEditor");
        compare(editor.rowIndex, 1);
        compare(child(editor, "templateProblem").text, "die Vorlage");
        compare(child(editor, "slotsProblem").text, "die Fotos");
        verify(!!findChild(editor, "pickTemplate"), "Object exists");
    }

    function test_a_sessions_buzzers_are_picked_from_the_boxs() {
        const shown = openedPage("collage");
        const picks = child(shown, "buzzerPicks");
        verify(!!findChild(picks, "buzzer-buzzer-1"), "Object exists");
        verify(!!findChild(picks, "buzzer-buzzer-2"), "Object exists");
        compare(findChild(picks, "buzzer-buzzer-3"), null);
    }

    function test_a_trigger_shows_its_problem() {
        stubAdmin.sessions.setProperty(0, "triggers", ["buzzer-1"]);
        stubAdmin.fieldProblems = { "sessions[0].triggers[0]": "'buzzer-1' already starts another session" };
        const shown = openedPage("single");
        compare(child(shown, "triggerProblem").text, "'buzzer-1' already starts another session");
    }

    // A long template name gives way, so the buttons after it stay on the page.
    function test_a_long_collage_name_leaves_the_buttons_on_the_page() {
        stubAdmin.sessions.setProperty(0, "isCollage", true);
        stubAdmin.sessions.setProperty(0, "templateFile", "templates/a-very-long-collage-template-name-for-the-wedding-of-two-people-and-all-their-guests-in-the-garden.svg");
        stubAdmin.fieldProblems = { "sessions[0].max_copies": "must be at most 10" };
        const shown = openedPage("single");
        const name = child(shown, "templateName");
        compare(name.visible, true);
        verify(name.mapToItem(testCase, name.width, 0).x <= 900, "the name gives way");
        for (const button of ["pickTemplate", "noCollage", "pickCollageFont"]) {
            const found = child(shown, button);
            verify(found.mapToItem(testCase, found.width, 0).x <= 900, button);
        }
        // The copies problem has a line of its own below the field, so it takes no room from it.
        const copies = child(shown, "maxCopies");
        const problem = child(shown, "copiesProblem");
        compare(problem.text, "must be at most 10");
        verify(problem.mapToItem(testCase, 0, 0).y >= copies.mapToItem(testCase, 0, copies.height).y);
    }
}
