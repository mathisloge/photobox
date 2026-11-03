// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "CountdownOverlay"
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
        id: overlayComponent
        CountdownOverlay {
            theme: stubTheme
        }
    }

    function test_hidden_at_zero() {
        const overlay = createTemporaryObject(overlayComponent, testCase, {
            value: 0
        });
        verify(!overlay.visible);
        overlay.value = 2;
        verify(overlay.visible);
        compare(overlay.text, "2");
    }

    function test_it_takes_the_colour_of_the_event() {
        const overlay = createTemporaryObject(overlayComponent, testCase, {
            value: 3
        });
        verify(Qt.colorEqual(overlay.color, stubTheme.paper));
    }
}
