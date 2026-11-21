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
    name: "BuzzerPicks"
    when: windowShown
    visible: true
    width: 900
    height: 200

    // Stands in for a row of the session model.
    QtObject {
        id: stubSession
        property var triggers: []
    }

    Component {
        id: picksComponent
        BuzzerPicks {
            width: 900
            session: stubSession
            buzzerIds: ["buzzer-1", "buzzer-2"]
        }
    }

    function init() {
        stubSession.triggers = [];
    }

    function box(picks, id) {
        const found = findChild(picks, "buzzer-" + id);
        verify(!!found, "Object exists");
        return found;
    }

    function test_each_buzzer_shows_whether_it_starts_the_session() {
        stubSession.triggers = ["buzzer-2"];
        const picks = createTemporaryObject(picksComponent, testCase);
        verify(!!picks, "Component exists");
        compare(box(picks, "buzzer-1").checked, false);
        compare(box(picks, "buzzer-2").checked, true);
    }

    function test_a_tap_adds_and_takes_back_a_buzzer() {
        const picks = createTemporaryObject(picksComponent, testCase);
        mouseClick(box(picks, "buzzer-1"));
        tryCompare(box(picks, "buzzer-1"), "checked", true);
        compare(stubSession.triggers, ["buzzer-1"]);
        mouseClick(box(picks, "buzzer-1"));
        tryCompare(box(picks, "buzzer-1"), "checked", false);
        compare(stubSession.triggers, []);
    }

    function test_a_trigger_the_box_does_not_know_can_be_taken_out() {
        stubSession.triggers = ["old", "buzzer-1"];
        const picks = createTemporaryObject(picksComponent, testCase);
        compare(box(picks, "old").checked, true);
        mouseClick(box(picks, "old"));
        tryCompare(stubSession, "triggers", ["buzzer-1"]);
        // It is gone from the box and from the session, so nothing is left to tick.
        tryCompare(picks, "unknownTriggers", []);
        compare(box(picks, "buzzer-1").checked, true);
    }

    function test_a_trigger_the_box_does_not_know_stays() {
        stubSession.triggers = ["old"];
        const picks = createTemporaryObject(picksComponent, testCase);
        mouseClick(box(picks, "buzzer-2"));
        tryCompare(box(picks, "buzzer-2"), "checked", true);
        compare(stubSession.triggers, ["old", "buzzer-2"]);
    }

    function test_a_new_list_shows_at_once() {
        const picks = createTemporaryObject(picksComponent, testCase);
        stubSession.triggers = ["buzzer-1"];
        tryCompare(box(picks, "buzzer-1"), "checked", true);
    }

    // A tap must not cut the box off from the list, because the list also changes without one.
    function test_a_box_follows_the_list_after_a_tap() {
        const picks = createTemporaryObject(picksComponent, testCase);
        mouseClick(box(picks, "buzzer-1"));
        tryCompare(box(picks, "buzzer-1"), "checked", true);
        stubSession.triggers = [];
        tryCompare(box(picks, "buzzer-1"), "checked", false);
    }

    // The box lost the buzzer, so the pick says so until it is taken out on the session's page.
    function test_a_missing_buzzer_says_so() {
        stubSession.triggers = ["buzzer-9"];
        const picks = createTemporaryObject(picksComponent, testCase);
        const missing = box(picks, "buzzer-9");
        compare(missing.text, "buzzer-9 (fehlt)");
        compare(missing.checked, true);
        compare(Array.from(missing.StyleVariation.variations), ["danger"]);
        compare(box(picks, "buzzer-1").text, "buzzer-1");
        compare(Array.from(box(picks, "buzzer-1").StyleVariation.variations), []);
    }
}
