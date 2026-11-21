// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "WarningStrip"
    when: windowShown
    visible: true
    width: 800
    height: 450

    QtObject {
        id: stubTheme
        property color paper: "#fff8f0"
        property color ink: "#4a3328"
        property color accent: "#d9534f"
    }

    Component {
        id: stripComponent
        WarningStrip {
            theme: stubTheme
            cycleInterval: 100
        }
    }

    function warning(id) {
        return { id: id, text: "text " + id };
    }

    function list(ids) {
        return ids.map(id => warning(id));
    }

    function makeStrip(ids) {
        const strip = createTemporaryObject(stripComponent, testCase);
        strip.warnings = list(ids);
        return strip;
    }

    function test_one_warning_shows_without_a_counter() {
        const strip = makeStrip(["a"]);
        verify(strip.visible);
        compare(strip.shownId, "a");
        compare(strip.text, "text a");
        compare(findChild(strip, "warningCounter").visible, false);
    }

    function test_several_cycle_in_order_and_wrap() {
        const strip = makeStrip(["a", "b", "c"]);
        const counter = findChild(strip, "warningCounter");
        verify(counter.visible);
        compare(strip.shownId, "a");
        compare(counter.text, "1/3");
        tryCompare(strip, "shownId", "b");
        compare(counter.text, "2/3");
        tryCompare(strip, "shownId", "c");
        compare(counter.text, "3/3");
        tryCompare(strip, "shownId", "a");
        compare(counter.text, "1/3");
    }

    function test_a_new_warning_starts_again_from_the_top() {
        const strip = makeStrip(["a", "b", "c"]);
        tryCompare(strip, "shownId", "b");
        strip.warnings = list(["x", "a", "b", "c"]);
        compare(strip.shownId, "x");
    }

    function test_a_changed_text_updates_in_place() {
        const strip = makeStrip(["a", "b", "c"]);
        tryCompare(strip, "shownId", "b");
        strip.warnings = [warning("a"), { id: "b", text: "other" }, warning("c")];
        compare(strip.shownId, "b");
        compare(strip.text, "other");
    }

    function test_another_warning_going_away_keeps_the_place() {
        const strip = makeStrip(["a", "b", "c"]);
        tryCompare(strip, "shownId", "b");
        strip.warnings = list(["b", "c"]);
        compare(strip.shownId, "b");
        compare(findChild(strip, "warningCounter").text, "1/2");
    }

    function test_the_shown_warning_going_away_moves_on() {
        const strip = makeStrip(["a", "b", "c"]);
        tryCompare(strip, "shownId", "b");
        strip.warnings = list(["a", "c"]);
        compare(strip.shownId, "c");
    }

    function test_the_last_shown_warning_going_away_wraps_to_the_first() {
        const strip = makeStrip(["a", "b", "c"]);
        tryCompare(strip, "shownId", "c");
        strip.warnings = list(["a", "b"]);
        compare(strip.shownId, "a");
    }

    function test_no_warnings_hide_the_strip() {
        const strip = makeStrip(["a", "b"]);
        verify(strip.visible);
        strip.warnings = [];
        compare(strip.visible, false);
    }

    function test_a_strip_made_with_warnings_shows_the_first() {
        const strip = createTemporaryObject(stripComponent, testCase, { warnings: list(["a", "b"]) });
        compare(strip.shownId, "a");
        compare(strip.text, "text a");
    }
}
