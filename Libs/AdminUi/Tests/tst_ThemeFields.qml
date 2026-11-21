// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Qt.labs.StyleKit
import QtQuick.Controls as QQC
import Photobox.Admin

TestCase {
    id: testCase
    StyleKit.style: PhotoboxStyle {}
    name: "ThemeFields"
    when: windowShown
    visible: true
    width: 900
    height: 600

    // Stands in for the admin view model and the event's look.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property var fieldProblems: ({})
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property url stickFolder: "file:///media"
        property bool importing: false
        signal imported(string relative_path, int place)
        signal importFailed(string message)
        function importFile(file, place) {}
        property QtObject event: QtObject {
            property color paperColor: "#f2e9dc"
            property color inkColor: "#2b1d17"
            property color accentColor: "#c2185b"
            property string titleFont: ""
            property QtObject lookSection: QtObject {
                property string label: "Aussehen"
                property bool changed: false
                property bool busy: false
                property bool saving: false
                property bool waitsForGuests: true
                property var changedFields: []
                property var problems: []
                property var fieldProblems: ({})
                function apply() {}
                function discard() {}
            }
        }
    }

    Component {
        id: lookPageComponent
        LookPage {
            width: 900
            height: 600
            admin: stubAdmin
        }
    }

    Component {
        id: fieldsComponent
        ThemeFields {
            width: 900
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.event.paperColor = "#f2e9dc";
        stubAdmin.event.titleFont = "";
        stubAdmin.fieldProblems = {};
        stubAdmin.event.lookSection.changedFields = [];
    }

    function test_the_look_page_brings_its_section() {
        const page = createTemporaryObject(lookPageComponent, testCase);
        verify(!!page, "Component exists");
        compare(page.section, stubAdmin.event.lookSection);
        compare(page.title, "Aussehen");
        compare(page.group, "Vorbereitung");
        compare(page.claims, ["theme"]);
        compare(findChild(page, "saveBar").active, true);
        // Each caption marks its own unsaved edit.
        const paper = findChild(findChild(page, "paperColor"), "colorLabel");
        const font = findChild(page, "fontLabel");
        compare(paper.changed, false);
        compare(font.changed, false);
        stubAdmin.event.lookSection.changedFields = ["theme.paper", "theme.title_font"];
        compare(paper.changed, true);
        compare(font.changed, true);
        compare(findChild(findChild(page, "inkColor"), "colorLabel").changed, false);
        stubAdmin.fieldProblems = { "theme.title_font": "must be a file inside the event folder" };
        compare(findChild(page, "fontProblem").text, "must be a file inside the event folder");
    }

    function test_a_picked_colour_writes_the_property() {
        const fields = createTemporaryObject(fieldsComponent, testCase);
        verify(!!fields, "Component exists");
        const row = findChild(fields, "paperColor");
        const dialog = findChild(row, "colorDialog");
        verify(!!dialog, "Object exists");
        mouseClick(findChild(row, "pickColor"));
        tryCompare(dialog, "visible", true);
        dialog.selectedColor = "#112233";
        dialog.accepted();
        verify(Qt.colorEqual(stubAdmin.event.paperColor, "#112233"));
        dialog.close();
        verify(Qt.colorEqual(findChild(row, "swatch").color, "#112233"));
    }

    function test_a_copied_font_writes_the_property_and_can_be_taken_back() {
        const fields = createTemporaryObject(fieldsComponent, testCase);
        compare(findChild(fields, "pickFont").place, 2);
        compare(findChild(fields, "clearFont").visible, false);
        findChild(fields, "pickFont").copying = true;
        stubAdmin.imported("fonts/schoen.ttf", 2);
        tryCompare(stubAdmin.event, "titleFont", "fonts/schoen.ttf");
        compare(findChild(fields, "titleFont").text, "fonts/schoen.ttf");
        const clear = findChild(fields, "clearFont");
        tryCompare(clear, "visible", true);
        mouseClick(clear);
        tryCompare(stubAdmin.event, "titleFont", "");
    }

    function test_a_failed_copy_says_why() {
        const fields = createTemporaryObject(fieldsComponent, testCase);
        findChild(fields, "pickFont").copying = true;
        stubAdmin.importFailed("kaputt");
        tryCompare(findChild(fields, "fontCopyProblem"), "text", "kaputt");
    }

    // The dialog lies on the window's overlay, so it must not stay when the menu closes under it.
    function test_the_dialog_goes_when_the_page_does() {
        const fields = createTemporaryObject(fieldsComponent, testCase);
        const row = findChild(fields, "inkColor");
        const dialog = findChild(row, "colorDialog");
        mouseClick(findChild(row, "pickColor"));
        tryCompare(dialog, "visible", true);
        fields.visible = false;
        tryCompare(dialog, "visible", false);
    }
    // A dialog in a window of its own would open beside the menu, as a grey window named after the app.
    function test_the_colour_dialog_opens_inside_the_menu() {
        const fields = createTemporaryObject(fieldsComponent, testCase);
        const dialog = findChild(findChild(fields, "paperColor"), "colorDialog");
        compare(dialog.popupType, QQC.Popup.Item);
    }
}
