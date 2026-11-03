// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "ShotsTable"
    when: windowShown
    visible: true
    width: 800
    height: 450

    // One grey pixel, so the tests need no image file.
    readonly property string shot: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGNoAAAAggCBd81ytgAAAABJRU5ErkJggg=="

    Component {
        id: tableComponent
        ShotsTable {
            anchors.fill: parent
        }
    }

    function photos(table) {
        const found = [];
        for (let i = 0; i < table.children.length; ++i) {
            if (table.children[i].objectName === "tablePhoto")
                found.push(table.children[i]);
        }
        return found;
    }

    function test_one_photo_per_shot() {
        const table = createTemporaryObject(tableComponent, testCase, { shots: [shot, shot, shot] });
        verify(table);
        compare(photos(table).length, 3);
    }

    function test_the_photos_lie_at_their_own_tilts() {
        const table = createTemporaryObject(tableComponent, testCase, { shots: [shot, shot, shot, shot, shot] });
        const tilts = photos(table).map(photo => Math.round(photo.spot.tilt)).sort((a, b) => a - b);
        compare(tilts, [-8, -6, 14, 20, 30]);
    }

    function test_a_photo_that_is_gone_hides_itself() {
        ignoreWarning(new RegExp("Cannot open"));
        const table = createTemporaryObject(tableComponent, testCase, { shots: [shot, "file:///does/not/exist.jpg"] });
        const found = photos(table);
        tryCompare(found[0], "visible", true);
        tryCompare(found[1], "status", Image.Error);
        compare(found[1].visible, false);
    }

    function test_nothing_lies_on_an_empty_table() {
        const table = createTemporaryObject(tableComponent, testCase);
        compare(photos(table).length, 0);
    }

    function test_a_hidden_table_stops_its_drift() {
        const table = createTemporaryObject(tableComponent, testCase, { shots: [shot] });
        const photo = photos(table)[0];
        tryVerify(() => photo.drifting);
        table.visible = false;
        verify(!photo.drifting);
        table.visible = true;
        verify(photo.drifting);
    }
}
