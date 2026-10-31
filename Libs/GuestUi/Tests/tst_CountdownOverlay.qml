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

    Component {
        id: overlayComponent
        CountdownOverlay {}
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
}
