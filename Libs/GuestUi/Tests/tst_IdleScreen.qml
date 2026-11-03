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

    ListModel {
        id: oddSessions
    }

    // Stands in for the event's look.
    QtObject {
        id: stubTheme
        property color paper: "#f2e9dc"
        property color ink: "#4a3328"
        property color accent: "#c2185b"
        property string titleFamily: ""
    }

    Component {
        id: idleComponent
        IdleScreen {
            width: 400
            height: 300
            sessions: twoSessions
            theme: stubTheme
        }
    }

    function fillSessions(count, name) {
        oddSessions.clear();
        for (let i = 0; i < count; ++i)
            oddSessions.append({ sessionId: "session-" + i, name: name, color: "#c2185b" });
    }

    function verifyOnScreen(screen, item) {
        const corner = item.mapToItem(screen, 0, 0);
        verify(corner.x >= 0);
        verify(corner.y >= 0);
        verify(corner.x + item.width <= screen.width);
        verify(corner.y + item.height <= screen.height);
    }

    function screenSizes_data() {
        return [
            { tag: "720p", width: 1280, height: 720 },
            { tag: "1080p", width: 1920, height: 1080 }
        ];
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

    function test_a_long_event_name_stays_on_the_screen_data() {
        return screenSizes_data();
    }

    function test_a_long_event_name_stays_on_the_screen(data) {
        const screen = createTemporaryObject(idleComponent, testCase, {
            width: data.width,
            height: data.height,
            eventName: "Die wirklich sehr lange Hochzeitsfeier von Anna und Ben im Schloss am See"
        });
        const title = findChild(screen, "eventTitle");
        waitForRendering(screen);
        verifyOnScreen(screen, title);
        verify(title.contentWidth <= title.width);
        compare(title.lineCount, 1);
        verify(title.fontInfo.pixelSize >= 32);
    }

    function test_the_title_uses_the_events_font() {
        stubTheme.titleFamily = "Great Vibes";
        const screen = createTemporaryObject(idleComponent, testCase, { eventName: "Anna & Ben" });
        compare(findChild(screen, "eventTitle").font.family, "Great Vibes");
        compare(findChild(screen, "eventTitle").textFormat, Text.PlainText);
        stubTheme.titleFamily = "";
    }

    function test_markup_in_a_session_name_is_shown_as_text() {
        fillSessions(1, "<b>Party</b>");
        const screen = createTemporaryObject(idleComponent, testCase, { sessions: oddSessions });
        const label = sessionButtons(screen)[0].contentItem;
        compare(label.textFormat, Text.PlainText);
        compare(label.text, "<b>Party</b>");
    }

    function test_twelve_sessions_wrap_and_stay_on_the_screen_data() {
        return screenSizes_data();
    }

    function test_twelve_sessions_wrap_and_stay_on_the_screen(data) {
        fillSessions(12, "Eine Collage mit einem sehr langen Namen");
        const screen = createTemporaryObject(idleComponent, testCase, {
            width: data.width,
            height: data.height,
            sessions: oddSessions,
            anyBuzzer: true
        });
        waitForRendering(screen);
        const buttons = sessionButtons(screen);
        compare(buttons.length, 12);
        for (const button of buttons)
            verifyOnScreen(screen, button);
        verifyOnScreen(screen, findChild(screen, "buzzerHint"));
        verify(buttons[0].contentItem.contentWidth <= buttons[0].contentItem.width);
    }

    function test_no_sessions_leave_the_title_alone() {
        oddSessions.clear();
        const screen = createTemporaryObject(idleComponent, testCase, { sessions: oddSessions, eventName: "Anna & Ben" });
        compare(sessionButtons(screen).length, 0);
        verify(findChild(screen, "eventTitle").visible);
    }

    function test_the_hint_follows_the_buzzers() {
        const screen = createTemporaryObject(idleComponent, testCase);
        const hint = findChild(screen, "buzzerHint");
        verify(!hint.visible);
        screen.anyBuzzer = true;
        verify(hint.visible);
        screen.acceptsInput = false;
        verify(!hint.visible);
    }

    function test_a_covering_stage_hides_what_lies_behind_it() {
        const screen = createTemporaryObject(idleComponent, testCase, { eventName: "Anna & Ben" });
        const title = findChild(screen, "eventTitle");
        verify(title.visible);
        screen.fullScreen = true;
        tryCompare(title, "visible", false);
        screen.fullScreen = false;
        verify(title.visible);
    }
}
