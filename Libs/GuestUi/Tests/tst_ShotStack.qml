// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "ShotStack"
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

    Component {
        id: stackComponent
        ShotStack {
            anchors.fill: parent
        }
    }

    function lying(stack) {
        const found = [];
        for (let i = 0; i < stack.children.length; ++i) {
            const child = stack.children[i];
            if (child.objectName === "stackPhoto" && child.visible)
                found.push(child);
        }
        return found;
    }

    function photoShowing(stack, source) {
        for (let i = 0; i < stack.children.length; ++i) {
            if (stack.children[i].objectName === "stackPhoto" && stack.children[i].source === source)
                return stack.children[i];
        }
        return null;
    }

    function test_a_new_shot_shows_big_and_lands_on_the_stack() {
        const stack = createTemporaryObject(stackComponent, testCase, { shots: [pixels[0]], big: pixels[0] });
        verify(stack);
        const big = findChild(stack, "bigPhoto");
        tryCompare(big, "visible", true);
        verify(big.width > testCase.width / 2);
        compare(lying(stack).length, 0);
        stack.big = "";
        // It shows on every frame of the flight and lands without a gap.
        for (let frame = 0; stack.inTheAir && frame < 300; ++frame) {
            verify(big.visible);
            wait(16);
        }
        verify(!stack.inTheAir);
        verify(big.width < testCase.width / 4);
        compare(big.visible, false);
        compare(lying(stack).length, 1);
    }

    function test_the_stack_does_not_blink_when_the_next_shot_arrives() {
        const stack = createTemporaryObject(stackComponent, testCase, { shots: [pixels[0], pixels[1]] });
        tryVerify(() => lying(stack).length === 2);
        stack.shots = [pixels[0], pixels[1], pixels[2]];
        stack.big = pixels[2];
        compare(lying(stack).length, 2);
    }

    function test_the_next_shot_is_big_again_after_a_landing() {
        const stack = createTemporaryObject(stackComponent, testCase, { shots: [pixels[0]], big: pixels[0] });
        stack.big = "";
        const big = findChild(stack, "bigPhoto");
        tryCompare(big, "visible", false);
        stack.shots = [pixels[0], pixels[1]];
        stack.big = pixels[1];
        tryCompare(big, "visible", true);
        compare(big.source, pixels[1]);
        tryVerify(() => lying(stack).length === 1);
        compare(lying(stack)[0].source, pixels[0]);
    }

    function test_only_the_newest_four_lie_on_the_stack() {
        const stack = createTemporaryObject(stackComponent, testCase, { shots: pixels });
        tryVerify(() => lying(stack).length === 4);
        const sources = lying(stack).map(photo => photo.source).sort();
        compare(sources, pixels.slice(-4).sort());
    }

    function test_a_shot_that_is_gone_is_left_out() {
        ignoreWarning(new RegExp("Cannot open"));
        const stack = createTemporaryObject(stackComponent, testCase, { shots: [pixels[0], "file:///does/not/exist.jpg"] });
        tryCompare(photoShowing(stack, "file:///does/not/exist.jpg"), "status", Image.Error);
        tryVerify(() => lying(stack).length === 1);
        compare(lying(stack)[0].source, pixels[0]);
    }

    function test_a_big_shot_that_is_gone_shows_nothing() {
        ignoreWarning(new RegExp("Cannot open"));
        const stack = createTemporaryObject(stackComponent, testCase, { big: "file:///does/not/exist.jpg" });
        const big = findChild(stack, "bigPhoto");
        tryCompare(big, "status", Image.Error);
        compare(big.visible, false);
    }
}
