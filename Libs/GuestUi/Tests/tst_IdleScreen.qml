// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "IdleScreen"
    when: windowShown
    // TestCase is invisible by default, which would hide everything created in it.
    visible: true
    width: 800
    height: 600

    ListModel {
        id: twoSessions
        ListElement {
            sessionId: "single"
            name: "Einzelfoto"
            color: "#c2185b"
        }
        ListElement {
            sessionId: "single-2"
            name: "Noch eins"
            color: "#7b5e57"
        }
    }

    Component {
        id: idleComponent
        IdleScreen {
            width: 400
            height: 300
            sessions: twoSessions
        }
    }

    SignalSpy {
        id: requestSpy
        signalName: "sessionRequested"
    }

    function sessionButtons(screen) {
        const row = findChild(screen, "sessionRow");
        const buttons = [];
        for (let i = 0; i < row.children.length; ++i) {
            if (row.children[i].objectName === "sessionButton")
                buttons.push(row.children[i]);
        }
        return buttons;
    }

    function test_one_button_per_session() {
        const screen = createTemporaryObject(idleComponent, testCase);
        verify(screen);
        compare(sessionButtons(screen).length, 2);
    }

    function test_click_requests_session() {
        const screen = createTemporaryObject(idleComponent, testCase);
        requestSpy.target = screen;
        requestSpy.clear();
        const buttons = sessionButtons(screen);
        waitForRendering(screen);
        mouseClick(buttons[1]);
        compare(requestSpy.count, 1);
        compare(requestSpy.signalArguments[0][0], "single-2");
    }

    function test_a_paused_box_takes_no_start() {
        const screen = createTemporaryObject(idleComponent, testCase, { paused: true });
        requestSpy.target = screen;
        requestSpy.clear();
        waitForRendering(screen);
        mouseClick(sessionButtons(screen)[0]);
        compare(requestSpy.count, 0);
        verify(findChild(screen, "pausedHint").visible);
    }

    // A guest in a session sees nothing of the change that waits for them.
    function test_the_hint_waits_until_the_session_ended() {
        const screen = createTemporaryObject(idleComponent, testCase, { paused: true, acceptsInput: false });
        verify(!findChild(screen, "pausedHint").visible);
    }

    function test_buttons_hidden_while_busy() {
        const screen = createTemporaryObject(idleComponent, testCase);
        screen.acceptsInput = false;
        verify(!findChild(screen, "sessionRow").visible);
    }
}
