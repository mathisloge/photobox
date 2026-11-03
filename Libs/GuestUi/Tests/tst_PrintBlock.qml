// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "PrintBlock"
    when: windowShown
    // TestCase is invisible by default, which would hide everything created in it.
    visible: true
    width: 600
    height: 400

    QtObject {
        id: stubTheme
        property color paper: "#f2e9dc"
        property color ink: "#4a3328"
        property color accent: "#c2185b"
        property string titleFamily: ""
    }

    Component {
        id: blockComponent
        PrintBlock {
            width: 420
            theme: stubTheme
        }
    }

    Component {
        id: spyComponent
        SignalSpy {}
    }

    function createBlock(properties) {
        return createTemporaryObject(blockComponent, testCase, Object.assign({
            maxCopies: 3,
            confirmMs: 4000
        }, properties));
    }

    function test_asks_for_a_tap_first() {
        const block = createBlock({ copies: 0 });
        compare(findChild(block, "printLabel").text, "Tippe hier, um es zu drucken");
    }

    function test_counts_copies() {
        const block = createBlock({ copies: 1 });
        const label = findChild(block, "printLabel");
        compare(label.text, "1 Kopie · Druck in 4 s");
        block.copies = 2;
        compare(label.text, "2 Kopien · Druck in 4 s");
        compare(findChild(block, "copiesCount").text, "2 / 3");
    }

    function test_counts_when_the_delay_arrives_late() {
        // Always mode opens with a copy before the view model passes on the delay.
        const block = createBlock({ copies: 1, confirmMs: 0 });
        block.confirmMs = 4000;
        compare(findChild(block, "printLabel").text, "1 Kopie · Druck in 4 s");
    }

    function test_says_when_it_prints() {
        const block = createBlock({ copies: 2, sent: true });
        compare(findChild(block, "printLabel").text, "2 Kopien werden gedruckt …");
        block.copies = 1;
        compare(findChild(block, "printLabel").text, "1 Kopie wird gedruckt …");
    }

    function test_its_height_stays_the_same_in_every_state() {
        const block = createBlock({ copies: 0 });
        const height = block.height;
        verify(height > 0);
        block.copies = 1;
        compare(block.height, height);
        block.copies = 3;
        compare(block.height, height);
        block.sent = true;
        compare(block.height, height);
    }

    function test_one_card_per_copy_lies_filled() {
        const block = createBlock({ copies: 2 });
        const filled = [];
        for (let i = 0; i < 3; ++i)
            filled.push(findChild(block, "copyCard" + i).filled);
        compare(filled, [true, true, false]);
    }

    function test_many_copies_stay_within_the_block() {
        const block = createBlock({ copies: 20, maxCopies: 40 });
        waitForRendering(block);
        const row = findChild(block, "copyCards");
        verify(row.mapToItem(block, 0, 0).x + row.width <= block.width);
    }

    function test_the_first_step_names_the_buzzer_only_when_there_is_one() {
        const block = createBlock({ copies: 0 });
        const step = findChild(block, "printFirstStepText");
        verify(step.text.indexOf("Buzzer") < 0);
        block.buzzer = true;
        verify(step.text.indexOf("Buzzer") >= 0);
    }

    function test_a_tap_asks_for_a_copy() {
        const block = createBlock({ copies: 0 });
        const spy = createTemporaryObject(spyComponent, testCase, { target: block, signalName: "tapped" });
        mouseClick(block);
        compare(spy.count, 1);
    }
}
