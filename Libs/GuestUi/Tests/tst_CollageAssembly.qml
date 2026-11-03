// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "CollageAssembly"
    when: windowShown
    visible: true
    width: 800
    height: 450

    // Six different grey pixels, so the tests need no image files.
    readonly property list<string> pixels: [
        "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGOQAwAAIAAfa4ND6wAAAABJRU5ErkJggg==",
        "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGNwAwAASABHS1emogAAAABJRU5ErkJggg==",
        "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGPIAwAAcABvRwC7twAAAABJRU5ErkJggg==",
        "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGOYBgAAmACXII84hQAAAABJRU5ErkJggg==",
        "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGPYBwAAwAC/+MJJqwAAAABJRU5ErkJggg==",
        "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGN4BgAA6ADnJ9uH/gAAAABJRU5ErkJggg=="
    ]

    readonly property var fourBoxes: [
        { x: 0.05, y: 0.05, width: 0.42, height: 0.42 },
        { x: 0.53, y: 0.05, width: 0.42, height: 0.42 },
        { x: 0.05, y: 0.53, width: 0.42, height: 0.42 },
        { x: 0.53, y: 0.53, width: 0.42, height: 0.42 }
    ]

    QtObject {
        id: stubTheme
        property color paper: "#f2e9dc"
        property color ink: "#4a3328"
    }

    Component {
        id: assemblyComponent
        CollageAssembly {
            anchors.fill: parent
            theme: stubTheme
            aspect: 1.5
        }
    }

    function named(assembly, objectName) {
        const found = [];
        const walk = item => {
            for (let i = 0; i < item.children.length; ++i) {
                if (item.children[i].objectName === objectName)
                    found.push(item.children[i]);
                walk(item.children[i]);
            }
        };
        walk(assembly);
        return found;
    }

    function verifyInBox(assembly, photo, box) {
        const sheet = findChild(assembly, "collageSheet");
        const corner = sheet.mapToItem(assembly, box.x * sheet.width, box.y * sheet.height);
        verify(Math.abs(photo.x - corner.x) <= 2);
        verify(Math.abs(photo.y - corner.y) <= 2);
        verify(Math.abs(photo.width - box.width * sheet.width) <= 2);
        verify(Math.abs(photo.height - box.height * sheet.height) <= 2);
        compare(photo.rotation, 0);
    }

    function test_each_shot_lands_in_its_box() {
        const shots = pixels.slice(0, 4);
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: shots, slotBoxes: fourBoxes });
        verify(assembly);
        const photos = named(assembly, "assemblyPhoto");
        compare(photos.length, 4);
        tryCompare(photos[3], "progress", 1, 5000);
        for (let i = 0; i < 4; ++i) {
            verify(photos[i].visible);
            verifyInBox(assembly, photos[i], fourBoxes[i]);
        }
    }

    function test_the_shots_fly_one_after_the_other() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: pixels.slice(0, 2), slotBoxes: fourBoxes });
        const photos = named(assembly, "assemblyPhoto");
        tryVerify(() => photos[0].progress > 0);
        compare(photos[1].progress, 0);
        tryCompare(photos[0], "progress", 1);
    }

    function test_fewer_shots_than_boxes_leave_the_rest_empty() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: pixels.slice(0, 2), slotBoxes: fourBoxes });
        compare(named(assembly, "emptySlot").length, 4);
        const photos = named(assembly, "assemblyPhoto");
        compare(photos.length, 2);
        tryCompare(photos[1], "progress", 1, 3000);
        verifyInBox(assembly, photos[1], fourBoxes[1]);
    }

    function test_more_shots_than_boxes_keep_to_the_boxes() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: pixels, slotBoxes: fourBoxes });
        compare(named(assembly, "assemblyPhoto").length, 4);
    }

    function test_no_boxes_shows_only_the_text() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: pixels.slice(0, 2), slotBoxes: [] });
        compare(findChild(assembly, "collageSheet").visible, false);
        compare(named(assembly, "assemblyPhoto").length, 0);
        const text = findChild(assembly, "assemblyText");
        verify(text.visible);
        compare(text.text, "Eure Collage entsteht …");
    }

    function test_an_unknown_shape_shows_only_the_text() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { aspect: 0, shots: pixels.slice(0, 2), slotBoxes: fourBoxes });
        compare(findChild(assembly, "collageSheet").visible, false);
        compare(named(assembly, "assemblyPhoto").length, 0);
    }

    function test_it_hides_at_once_in_the_middle_of_a_flight() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: pixels.slice(0, 4), slotBoxes: fourBoxes });
        const photo = named(assembly, "assemblyPhoto")[0];
        tryVerify(() => photo.progress > 0);
        verify(assembly.pulsing);
        assembly.visible = false;
        compare(named(assembly, "assemblyPhoto").length, 0);
        compare(assembly.pulsing, false);
    }

    function test_boxes_that_go_away_in_the_middle_of_a_flight_leave_no_error() {
        failOnWarning(new RegExp("undefined"));
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: pixels.slice(0, 4), slotBoxes: fourBoxes });
        const photo = named(assembly, "assemblyPhoto")[0];
        tryVerify(() => photo.progress > 0);
        assembly.slotBoxes = [];
        compare(named(assembly, "assemblyPhoto").length, 0);
    }

    function test_the_flight_starts_at_the_stack() {
        const start = Qt.rect(600, 300, 100, 120);
        const assembly = createTemporaryObject(assemblyComponent, testCase, { flightStart: start, shots: pixels.slice(0, 2), slotBoxes: fourBoxes });
        const second = named(assembly, "assemblyPhoto")[1];
        compare(second.progress, 0);
        compare(second.x, 600);
        compare(second.y, 300);
        compare(second.width, 100);
        compare(second.height, 120);
    }

    function test_the_flight_starts_at_the_tilt_on_the_stack() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { startTilts: [-8, 5, -3], shots: pixels.slice(0, 3), slotBoxes: fourBoxes });
        compare(named(assembly, "assemblyPhoto")[2].rotation, -3);
    }

    function test_the_pulse_runs_on_after_the_flights() {
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: [pixels[0]], slotBoxes: fourBoxes });
        const photo = named(assembly, "assemblyPhoto")[0];
        tryCompare(photo, "progress", 1);
        verify(assembly.pulsing);
    }

    function test_a_shot_that_is_gone_leaves_its_box_empty() {
        ignoreWarning(new RegExp("Cannot open"));
        const assembly = createTemporaryObject(assemblyComponent, testCase, { shots: ["file:///does/not/exist.jpg"], slotBoxes: fourBoxes });
        const photo = named(assembly, "assemblyPhoto")[0];
        tryCompare(photo, "status", Image.Error);
        compare(photo.visible, false);
        compare(named(assembly, "emptySlot").length, 4);
        verify(named(assembly, "emptySlot")[0].visible);
    }
}
