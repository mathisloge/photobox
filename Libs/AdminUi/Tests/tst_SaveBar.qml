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
    name: "SaveBar"
    when: windowShown
    visible: true
    width: 900
    height: 400

    QtObject {
        id: stubAdmin
        property bool waitingForGuests: false
    }

    // Stands in for the printer page's section. It counts what the bar asks of it.
    QtObject {
        id: stubSection
        property string label: "Drucker"
        property bool changed: false
        property bool busy: false
        property bool saving: false
        property bool waitsForGuests: true
        property var changedFields: []
        property var problems: []
        property var fieldProblems: ({})
        property int applies: 0
        property int discards: 0
        function apply() {
            applies += 1;
        }
        function discard() {
            discards += 1;
        }
    }

    QtObject {
        id: stubPage
        property var section: stubSection
        function claimsField(field) {
            return field === "printer" || field.startsWith("printer.") || field.startsWith("printer[");
        }
    }

    Component {
        id: barComponent
        SaveBar {
            width: 900
            admin: stubAdmin
            page: stubPage
        }
    }

    function init() {
        stubAdmin.waitingForGuests = false;
        stubSection.changed = false;
        stubSection.busy = false;
        stubSection.saving = false;
        stubSection.waitsForGuests = true;
        stubSection.problems = [];
        stubSection.applies = 0;
        stubSection.discards = 0;
    }

    function child(bar, name) {
        const found = findChild(bar, name);
        verify(!!found, name);
        return found;
    }

    function collect(item, wanted) {
        const found = [];
        const visit = item => {
            if (wanted(item))
                found.push(item);
            for (let i = 0; i < item.children.length; ++i)
                visit(item.children[i]);
        };
        visit(item);
        return found;
    }

    function test_the_buttons_follow_changed() {
        const bar = createTemporaryObject(barComponent, testCase);
        const discard = child(bar, "discardChanges");
        const apply = child(bar, "applyChanges");
        compare(discard.enabled, false);
        compare(apply.enabled, false);
        stubSection.changed = true;
        compare(discard.enabled, true);
        compare(apply.enabled, true);
        stubSection.busy = true;
        compare(discard.enabled, false);
        compare(apply.enabled, false);
    }

    function test_the_note_says_what_changed_and_when_it_applies() {
        stubSection.changed = true;
        const bar = createTemporaryObject(barComponent, testCase);
        const note = child(bar, "saveNote");
        compare(note.visible, true);
        compare(note.text, "Geändert: Drucker");
        compare(child(bar, "guestNote").visible, true);
        compare(child(bar, "guestNote").text, "Gilt, sobald die Gäste fertig sind");
        stubSection.waitsForGuests = false;
        compare(child(bar, "guestNote").visible, false);
    }

    function test_a_waiting_save_says_so() {
        stubSection.changed = true;
        const bar = createTemporaryObject(barComponent, testCase);
        stubSection.busy = true;
        stubSection.saving = true;
        stubAdmin.waitingForGuests = true;
        compare(child(bar, "saveNote").text, "Wartet, bis die Gäste fertig sind …");
        compare(child(bar, "guestNote").visible, false);
    }

    // Another page's save waits for the guests, and this page's bar has nothing to wait for.
    function test_another_page_s_waiting_save_does_not_show_here() {
        stubSection.changed = true;
        const bar = createTemporaryObject(barComponent, testCase);
        stubSection.busy = true;
        stubAdmin.waitingForGuests = true;
        compare(child(bar, "saveNote").text, "Geändert: Drucker");
    }

    function test_the_buttons_reach_the_section() {
        stubSection.changed = true;
        const bar = createTemporaryObject(barComponent, testCase);
        mouseClick(child(bar, "applyChanges"));
        compare(stubSection.applies, 1);
        mouseClick(child(bar, "discardChanges"));
        compare(stubSection.discards, 1);
    }

    function test_the_apply_button_is_primary() {
        const bar = createTemporaryObject(barComponent, testCase);
        verify(child(bar, "applyChanges").StyleVariation.variations.includes("primary"));
    }

    function test_only_the_page_s_problems_show() {
        stubSection.problems = [{ file: "box.json", line: 0, field: "printer.destination", message: "leer" },
                                { file: "box.json", line: 0, field: "sessions[0].name", message: "anders" },
                                { file: "box.json", line: 0, field: "", message: "kaputt" }];
        const bar = createTemporaryObject(barComponent, testCase);
        const list = child(bar, "saveProblems");
        compare(list.visible, true);
        const texts = collect(list, item => item.objectName === "problem").map(label => label.text);
        compare(texts, ["box.json printer.destination: leer", "box.json: kaputt"]);
    }
}
