// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "NextRoundNote"
    when: windowShown
    visible: true
    width: 400
    height: 200

    QtObject {
        id: stubTheme
        property color ink: "#4a3328"
    }

    Component {
        id: noteComponent
        NextRoundNote {
            theme: stubTheme
        }
    }

    function test_counts_down() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 2000, revision: 1 });
        compare(note.text, "Nächste Runde in 2 s");
        tryCompare(note, "text", "Nächste Runde in 1 s", 1500);
    }

    function test_part_of_a_second_counts_as_a_whole_one() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 1500, revision: 1 });
        compare(note.text, "Nächste Runde in 2 s");
    }

    function test_restarts_on_a_new_revision() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 2000, revision: 1 });
        tryCompare(note, "text", "Nächste Runde in 1 s", 1500);
        note.ms = 5000;
        compare(note.text, "Nächste Runde in 1 s");
        note.revision = 2;
        compare(note.text, "Nächste Runde in 5 s");
    }

    function test_the_same_time_again_restarts_as_well() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 2000, revision: 1 });
        tryCompare(note, "text", "Nächste Runde in 1 s", 1500);
        note.revision = 2;
        compare(note.text, "Nächste Runde in 2 s");
    }

    function test_never_shows_below_zero() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 1000, revision: 1 });
        tryCompare(note, "text", "Nächste Runde in 0 s", 1500);
        wait(1200);
        compare(note.text, "Nächste Runde in 0 s");
    }

    function test_hidden_it_does_not_tick() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 2000, revision: 1 });
        verify(note.ticking);
        note.visible = false;
        compare(note.ticking, false);
    }

    function test_a_new_time_set_while_hidden_counts_once_it_shows() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 2000, revision: 1 });
        note.visible = false;
        note.ms = 5000;
        note.revision = 2;
        note.visible = true;
        verify(note.ticking);
        compare(note.text, "Nächste Runde in 5 s");
        tryCompare(note, "text", "Nächste Runde in 4 s", 1500);
    }

    function test_without_a_time_it_stays_away() {
        const note = createTemporaryObject(noteComponent, testCase, { ms: 0, revision: 0 });
        compare(note.visible, false);
    }
}
