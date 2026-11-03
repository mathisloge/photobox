// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "LiveStage"
    when: windowShown
    visible: true
    width: 800
    height: 450

    Component {
        id: stageComponent
        LiveStage {}
    }

    function test_windowed_it_is_a_tilted_photo() {
        const stage = createTemporaryObject(stageComponent, testCase);
        verify(stage);
        compare(stage.rotation, -2.5);
        verify(stage.width < testCase.width);
        verify(stage.height < testCase.height);
        verify(stage.x + stage.width <= testCase.width);
        verify(!stage.covering);
    }

    function test_full_screen_it_fills_the_parent_straight() {
        const stage = createTemporaryObject(stageComponent, testCase);
        stage.fullScreen = true;
        tryCompare(stage, "width", testCase.width);
        tryCompare(stage, "height", testCase.height);
        tryCompare(stage, "rotation", 0);
        compare(stage.x, 0);
        compare(stage.y, 0);
        tryVerify(() => stage.covering);
    }

    function test_a_state_change_in_the_middle_of_the_move_wins() {
        const stage = createTemporaryObject(stageComponent, testCase);
        const windowedWidth = stage.width;
        const windowedHeight = stage.height;
        stage.fullScreen = true;
        wait(100);
        stage.fullScreen = false;
        verify(!stage.covering);
        tryCompare(stage, "rotation", -2.5);
        tryCompare(stage, "width", windowedWidth);
        tryCompare(stage, "height", windowedHeight);
    }
}
