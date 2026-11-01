// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Admin

TestCase {
    id: testCase
    name: "PinPad"
    when: windowShown
    visible: true
    width: 400
    height: 500

    Component {
        id: padComponent
        PinPad {}
    }

    Component {
        id: spyComponent
        SignalSpy {}
    }

    function test_typing_shows_dots_and_ok_emits_the_pin() {
        const pad = createTemporaryObject(padComponent, testCase);
        const entered = createTemporaryObject(spyComponent, testCase, { target: pad, signalName: "entered" });
        mouseClick(findChild(pad, "key2"));
        mouseClick(findChild(pad, "key4"));
        mouseClick(findChild(pad, "key6"));
        mouseClick(findChild(pad, "key8"));
        compare(findChild(pad, "dots").text, "●●●●");
        mouseClick(findChild(pad, "keyOk"));
        compare(entered.count, 1);
        compare(entered.signalArguments[0][0], "2468");
        compare(findChild(pad, "dots").text, "");
    }

    function test_a_lock_disables_the_keys_and_says_how_long() {
        const pad = createTemporaryObject(padComponent, testCase, { lockedSeconds: 30 });
        verify(!findChild(pad, "keys").enabled);
        compare(findChild(pad, "lockedLabel").text, "Gesperrt für 30 s");
        mouseClick(findChild(pad, "key1"));
        compare(pad.typed, "");
    }
}
