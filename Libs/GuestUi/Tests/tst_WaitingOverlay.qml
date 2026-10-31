// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "WaitingOverlay"
    when: windowShown
    // TestCase is invisible by default, which would hide everything created in it.
    visible: true
    width: 400
    height: 300

    Component {
        id: overlayComponent
        WaitingOverlay {
            anchors.fill: parent
        }
    }

    function test_visible_only_when_active() {
        const overlay = createTemporaryObject(overlayComponent, testCase, {
            active: false
        });
        verify(!overlay.visible);
        overlay.active = true;
        verify(overlay.visible);
        compare(findChild(overlay, "waitingLabel").text, "Einen Moment bitte …");
    }
}
