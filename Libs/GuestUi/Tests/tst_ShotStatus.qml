// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "ShotStatus"
    when: windowShown
    // TestCase is invisible by default, which would hide everything created in it.
    visible: true
    width: 400
    height: 300

    // Stands in for the event's look.
    QtObject {
        id: stubTheme
        property color paper: "#f2e9dc"
        property color ink: "#4a3328"
    }

    Component {
        id: statusComponent
        ShotStatus {
            anchors.fill: parent
            theme: stubTheme
        }
    }

    function test_counter_only_for_several_shots() {
        const status = createTemporaryObject(statusComponent, testCase, {
            shot: 1,
            shots: 1
        });
        const counter = findChild(status, "counterLabel");
        verify(!counter.visible);
        status.shots = 3;
        status.shot = 2;
        verify(counter.visible);
        compare(counter.text, "Bild 2 / 3");
        verify(Qt.colorEqual(counter.color, stubTheme.ink));
    }

    function test_prompt_only_while_waiting() {
        const status = createTemporaryObject(statusComponent, testCase, {
            shot: 2,
            shots: 3,
            waiting: false
        });
        const prompt = findChild(status, "promptLabel");
        verify(!prompt.visible);
        status.waiting = true;
        verify(prompt.visible);
        compare(prompt.text, "Tippe oder drücke für das nächste Foto");
    }
}
