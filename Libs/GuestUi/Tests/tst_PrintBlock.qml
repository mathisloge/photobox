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

    Component {
        id: blockComponent
        PrintBlock {}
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
        compare(label.text, "1 Abzug · Tippe für einen weiteren · Druck in 4 s");
        block.copies = 2;
        compare(label.text, "2 Abzüge · Tippe für einen weiteren · Druck in 4 s");
    }

    function test_counts_when_the_delay_arrives_late() {
        // Always mode opens with a copy before the view model passes on the delay.
        const block = createBlock({ copies: 1, confirmMs: 0 });
        block.confirmMs = 4000;
        compare(findChild(block, "printLabel").text, "1 Abzug · Tippe für einen weiteren · Druck in 4 s");
    }

    function test_says_when_it_prints() {
        const block = createBlock({ copies: 2, sent: true });
        compare(findChild(block, "printLabel").text, "2 Abzüge werden gedruckt …");
    }

    function test_a_tap_asks_for_a_copy() {
        const block = createBlock({ copies: 0 });
        const spy = createTemporaryObject(spyComponent, testCase, { target: block, signalName: "tapped" });
        mouseClick(block);
        compare(spy.count, 1);
    }
}
