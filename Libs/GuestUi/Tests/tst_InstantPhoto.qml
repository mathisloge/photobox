// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "InstantPhoto"
    when: windowShown
    visible: true
    width: 400
    height: 400

    Component {
        id: photoComponent
        InstantPhoto {
            width: 200
            height: 240
        }
    }

    function test_a_smooth_edge_lies_over_the_picture() {
        const photo = createTemporaryObject(photoComponent, testCase);
        const edge = findChild(photo, "pictureEdge");
        verify(edge.visible);
        verify(edge.antialiasing);
        compare(edge.width, photo.pictureSize.width + 2);
        compare(edge.height, photo.pictureSize.height + 2);
    }

    function test_without_a_frame_the_edge_is_gone() {
        const photo = createTemporaryObject(photoComponent, testCase, { framed: 0 });
        compare(findChild(photo, "pictureEdge").visible, false);
    }
}
