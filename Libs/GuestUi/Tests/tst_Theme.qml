// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "Theme"
    when: windowShown

    // Stands in for the guest view model's look.
    QtObject {
        id: stubGuest
        property color paperColor: "#f2e9dc"
        property color inkColor: "#2b1d17"
        property color accentColor: "#c2185b"
        property url titleFont: ""
    }

    Component {
        id: themeComponent
        Theme {
            guest: stubGuest
        }
    }

    function init() {
        stubGuest.paperColor = "#f2e9dc";
        stubGuest.titleFont = "";
    }

    function test_a_colour_change_reaches_the_screens() {
        const theme = createTemporaryObject(themeComponent, testCase);
        verify(!!theme, "Component exists");
        verify(Qt.colorEqual(theme.paper, "#f2e9dc"));
        stubGuest.paperColor = "#112233";
        verify(Qt.colorEqual(theme.paper, "#112233"));
    }

    function test_without_an_own_font_the_bundled_one_shows() {
        const theme = createTemporaryObject(themeComponent, testCase);
        tryCompare(theme.bundledFont, "status", FontLoader.Ready);
        compare(theme.titleFamily, "Great Vibes");
    }

    function test_taking_an_own_font_back_shows_the_bundled_one() {
        const ownFont = Qt.resolvedUrl("../Fonts/GreatVibes-Regular.ttf");
        stubGuest.titleFont = ownFont;
        const theme = createTemporaryObject(themeComponent, testCase);
        tryCompare(theme.eventFont, "status", FontLoader.Ready);
        stubGuest.titleFont = "";
        tryCompare(theme.eventFont, "status", FontLoader.Ready);
        tryCompare(theme, "titleFamily", "Great Vibes");
    }

    function test_a_missing_font_falls_back_to_the_bundled_one() {
        ignoreWarning(new RegExp("Cannot load font"));
        stubGuest.titleFont = "file:///nowhere/gone.ttf";
        const theme = createTemporaryObject(themeComponent, testCase);
        tryCompare(theme.eventFont, "status", FontLoader.Error);
        tryCompare(theme, "titleFamily", "Great Vibes");
    }
}
