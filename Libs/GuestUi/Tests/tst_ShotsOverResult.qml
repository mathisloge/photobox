// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "ShotsOverResult"
    when: windowShown
    visible: true
    width: 800
    height: 600

    readonly property list<string> shots: ["image://qr/c2hvdCAx", "image://qr/c2hvdCAy", "image://qr/c2hvdCAz"]

    Component {
        id: overlayComponent
        ShotsOverResult {
            x: 100
            y: 100
            width: 600
            height: 400
            // Short times, so the tests see several rounds.
            restMs: 60
            flightMs: 60
            viewMs: 60
            clearMs: 60
            active: true
        }
    }

    function photos(overlay) {
        const found = [];
        for (let i = 0; i < overlay.children.length; ++i) {
            if (overlay.children[i].objectName === "overResultPhoto")
                found.push(overlay.children[i]);
        }
        return found;
    }

    function showing(overlay) {
        return photos(overlay).filter(photo => photo.visible).length;
    }

    function test_the_collage_lies_free_first() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { restMs: 2000, shots: shots });
        verify(overlay);
        compare(photos(overlay).length, 3);
        wait(100);
        compare(showing(overlay), 0);
    }

    function test_the_shots_come_one_after_the_other_until_all_lie_on_it() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { viewMs: 150, shots: shots });
        tryVerify(() => showing(overlay) === 1, 2000);
        tryVerify(() => showing(overlay) === 2, 2000);
        tryVerify(() => showing(overlay) === 3, 2000);
    }

    function test_each_shot_lies_big_and_whole_in_the_middle() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { viewMs: 2000, restMs: 0, shots: shots, roomWidth: 500, roomHeight: 400 });
        const found = photos(overlay);
        tryCompare(found[0], "landed", true, 3000);
        const photo = found[0];
        compare(photo.status, Image.Ready);
        verify(Math.abs(photo.x + photo.width / 2 - overlay.width / 2) <= 2);
        verify(Math.abs(photo.y + photo.height / 2 - overlay.height / 2) <= 2);
        // It fills the room in one direction and stays within it in the other.
        verify(photo.width <= 500 && photo.height <= 400.5);
        verify(photo.width >= 480 || photo.height >= 380);
        // The picture has the photo's own shape, so nothing is cut off.
        const picture = photo.pictureSize;
        verify(Math.abs(picture.width / picture.height - photo.pictureAspect) <= 0.02);
    }

    function test_each_shot_can_be_looked_at_before_the_next_comes() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { viewMs: 1000, restMs: 0, shots: shots });
        const found = photos(overlay);
        tryCompare(found[0], "landed", true, 2000);
        wait(300);
        compare(showing(overlay), 1);
        tryCompare(found[1], "landed", true, 3000);
    }

    function test_a_shot_starts_outside_the_screen() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { restMs: 2000, shots: shots });
        for (const photo of photos(overlay)) {
            const corner = photo.mapToItem(testCase, 0, 0);
            const outside = corner.x + photo.width <= 0 || corner.y + photo.height <= 0 || corner.y >= testCase.height;
            verify(outside);
        }
    }

    function test_when_all_lie_on_it_the_collage_comes_back_and_it_starts_over() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { shots: shots });
        tryVerify(() => showing(overlay) === 3, 3000);
        tryVerify(() => showing(overlay) === 0, 3000);
        tryVerify(() => showing(overlay) === 3, 3000);
        tryVerify(() => showing(overlay) === 0, 3000);
    }

    function test_hidden_it_stops_and_holds_nothing() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { shots: shots });
        verify(overlay.looping);
        overlay.visible = false;
        compare(overlay.looping, false);
        compare(photos(overlay).length, 0);
    }

    function test_a_new_showing_starts_with_the_collage_free() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { shots: shots });
        tryVerify(() => showing(overlay) >= 1, 3000);
        overlay.restMs = 2000;
        overlay.visible = false;
        overlay.visible = true;
        compare(showing(overlay), 0);
    }

    function test_a_shot_that_is_gone_is_left_out_and_the_round_goes_on() {
        ignoreWarning(new RegExp("Cannot open"));
        const overlay = createTemporaryObject(overlayComponent, testCase, { shots: [shots[0], "file:///does/not/exist.jpg", shots[2]] });
        tryCompare(photos(overlay)[1], "status", Image.Error);
        tryVerify(() => showing(overlay) === 2, 3000);
        compare(photos(overlay)[1].visible, false);
        tryVerify(() => showing(overlay) === 0, 3000);
    }

    function test_a_single_photo_has_nothing_to_show() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { active: false, shots: [shots[0]] });
        compare(photos(overlay).length, 0);
        compare(overlay.looping, false);
    }

    function test_it_takes_no_taps() {
        const overlay = createTemporaryObject(overlayComponent, testCase, { shots: shots });
        compare(overlay.enabled, false);
    }
}
