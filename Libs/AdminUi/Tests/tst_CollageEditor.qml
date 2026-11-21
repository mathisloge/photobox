// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Qt.labs.StyleKit
import Photobox.Admin

TestCase {
    id: testCase
    StyleKit.style: PhotoboxStyle {}
    name: "CollageEditor"
    when: windowShown
    visible: true
    width: 900
    height: 800

    // A file, because a data address takes a path in Qt's image loader that leaks at exit.
    readonly property string onePixel: Qt.resolvedUrl("one-pixel.svg")

    // Stands in for a row of the session model.
    QtObject {
        id: stubSession
        property string sessionId: "collage"
        property bool isCollage: true
        property string templateFile: "templates/a.svg"
        property int captureMode: 0
        property var slots: ["b", "a"]
        property var availableSlots: ["a", "b", "c"]
        onTemplateFileChanged: isCollage = templateFile !== ""
    }

    // Stands in for the admin view model and its collage model, and records what they were asked for.
    QtObject {
        id: stubAdmin
        property url stickFolder: "file:///media"
        property bool importing: false
        signal imported(string relative_path, int place)
        signal importFailed(string message)
        function importFile(file, place) {}
        property QtObject collage: QtObject {
            property bool previewing: false
            property string session: ""
            property string preview: ""
            property string problem: ""
            property int reads: 0
            property int previews: 0
            property int usedRow: -1
            property string usedTemplate: ""
            function readTemplateSlots(row) {
                reads += 1;
            }
            function useTemplate(row, path) {
                usedRow = row;
                usedTemplate = path;
            }
            function previewSession(row) {
                previews += 1;
                session = stubSession.sessionId;
                preview = testCase.onePixel;
            }
        }
    }

    Component {
        id: editorComponent
        CollageEditor {
            width: 900
            admin: stubAdmin
            session: stubSession
            rowIndex: 2
        }
    }

    function init() {
        stubSession.templateFile = "templates/a.svg";
        stubSession.captureMode = 0;
        stubSession.slots = ["b", "a"];
        stubSession.availableSlots = ["a", "b", "c"];
        stubAdmin.collage.previewing = false;
        stubAdmin.collage.session = "";
        stubAdmin.collage.preview = "";
        stubAdmin.collage.problem = "";
        stubAdmin.collage.reads = 0;
        stubAdmin.collage.previews = 0;
        stubAdmin.collage.usedRow = -1;
        stubAdmin.collage.usedTemplate = "";
    }

    function slotControl(editor, row, name) {
        const list = findChild(editor, "slotList");
        tryVerify(() => list.itemAt(row) !== null);
        const control = findChild(list.itemAt(row), name);
        verify(!!control, "Object exists");
        return control;
    }

    function test_the_chosen_slots_come_first_and_the_rest_can_come_back() {
        const editor = createTemporaryObject(editorComponent, testCase);
        verify(!!editor, "Component exists");
        compare(findChild(editor, "slotList").count, 3);
        compare(slotControl(editor, 0, "slotOn").text, "b");
        compare(slotControl(editor, 1, "slotOn").text, "a");
        compare(slotControl(editor, 2, "slotOn").text, "c");
        compare(slotControl(editor, 0, "slotOn").checked, true);
        compare(slotControl(editor, 2, "slotOn").checked, false);
    }

    function test_a_slot_can_be_left_out_and_taken_back() {
        const editor = createTemporaryObject(editorComponent, testCase);
        mouseClick(slotControl(editor, 0, "slotOn"));
        tryCompare(stubSession, "slots", ["a"]);
        tryCompare(findChild(editor, "slotList"), "count", 3);
        tryVerify(() => slotControl(editor, 2, "slotOn").text === "c");
        mouseClick(slotControl(editor, 2, "slotOn"));
        tryCompare(stubSession, "slots", ["a", "c"]);
    }

    function test_up_and_down_change_the_order() {
        const editor = createTemporaryObject(editorComponent, testCase);
        compare(slotControl(editor, 0, "slotUp").enabled, false);
        compare(slotControl(editor, 1, "slotDown").enabled, false);
        // One that is left out has no place to move from.
        compare(slotControl(editor, 2, "slotUp").enabled, false);
        compare(slotControl(editor, 2, "slotDown").enabled, false);
        mouseClick(slotControl(editor, 0, "slotDown"));
        tryCompare(stubSession, "slots", ["a", "b"]);
        tryVerify(() => slotControl(editor, 1, "slotOn").text === "b");
        mouseClick(slotControl(editor, 1, "slotUp"));
        tryCompare(stubSession, "slots", ["b", "a"]);
    }

    function test_the_capture_mode_switch_writes_the_mode() {
        const editor = createTemporaryObject(editorComponent, testCase);
        const mode = findChild(editor, "captureMode");
        compare(mode.checked, false);
        mouseClick(mode);
        tryCompare(stubSession, "captureMode", 1);
        mouseClick(mode);
        tryCompare(stubSession, "captureMode", 0);
    }

    function test_the_preview_changes_after_a_press() {
        const editor = createTemporaryObject(editorComponent, testCase);
        const preview = findChild(editor, "preview");
        compare(String(preview.source), "");
        compare(preview.visible, false);
        mouseClick(findChild(editor, "previewCollage"));
        tryCompare(stubAdmin.collage, "previews", 1);
        tryVerify(() => String(preview.source) === testCase.onePixel);
        compare(preview.visible, true);
        tryCompare(preview, "status", Image.Ready);
    }

    function test_another_sessions_preview_stays_there() {
        stubAdmin.collage.session = "other";
        stubAdmin.collage.preview = testCase.onePixel;
        stubAdmin.collage.problem = "kaputt";
        const editor = createTemporaryObject(editorComponent, testCase);
        compare(findChild(editor, "preview").visible, false);
        compare(findChild(editor, "collageProblem").text, "");
        stubAdmin.collage.session = stubSession.sessionId;
        compare(findChild(editor, "collageProblem").text, "kaputt");
    }

    function test_the_preview_button_rests_while_one_is_made() {
        stubAdmin.collage.previewing = true;
        const editor = createTemporaryObject(editorComponent, testCase);
        compare(findChild(editor, "previewCollage").enabled, false);
    }

    function test_a_picked_template_goes_to_the_admin_with_its_row() {
        const editor = createTemporaryObject(editorComponent, testCase);
        findChild(editor, "pickTemplate").copying = true;
        stubAdmin.imported("templates/neu.svg", 0);
        tryCompare(stubAdmin.collage, "usedTemplate", "templates/neu.svg");
        compare(stubAdmin.collage.usedRow, 2);
    }

    function test_a_font_for_the_template_goes_to_the_fonts_and_says_so() {
        const editor = createTemporaryObject(editorComponent, testCase);
        const button = findChild(editor, "pickCollageFont");
        compare(button.place, 2);
        compare(findChild(editor, "addedFont").visible, false);
        button.copying = true;
        stubAdmin.imported("fonts/schoen.ttf", 2);
        tryVerify(() => findChild(editor, "addedFont").text.includes("fonts/schoen.ttf"));
        compare(findChild(editor, "addedFont").visible, true);
        compare(stubAdmin.collage.usedTemplate, "");
    }

    function test_no_collage_clears_the_template() {
        const editor = createTemporaryObject(editorComponent, testCase);
        const fields = findChild(editor, "collageFields");
        compare(fields.visible, true);
        mouseClick(findChild(editor, "noCollage"));
        tryCompare(stubSession, "templateFile", "");
        tryCompare(fields, "visible", false);
    }

    function test_slots_that_are_known_are_not_read_again() {
        createTemporaryObject(editorComponent, testCase);
        compare(stubAdmin.collage.reads, 0);
    }

    function test_the_slots_are_read_when_the_editor_starts_and_none_are_known() {
        stubSession.availableSlots = [];
        createTemporaryObject(editorComponent, testCase);
        compare(stubAdmin.collage.reads, 1);
    }

    // The page is built long before the menu opens, and a locked menu reads nothing.
    function test_the_slots_are_read_when_the_editor_comes_into_view() {
        stubSession.availableSlots = [];
        const editor = createTemporaryObject(editorComponent, testCase, { visible: false });
        compare(stubAdmin.collage.reads, 0);
        editor.visible = true;
        compare(stubAdmin.collage.reads, 1);
    }

    function test_a_second_preview_has_a_new_address() {
        const editor = createTemporaryObject(editorComponent, testCase);
        const preview = findChild(editor, "preview");
        mouseClick(findChild(editor, "previewCollage"));
        tryVerify(() => String(preview.source) === testCase.onePixel);
        stubAdmin.collage.preview = testCase.onePixel + "?2";
        tryVerify(() => String(preview.source) === testCase.onePixel + "?2");
        compare(preview.cache, false);
    }

    function test_a_long_slot_id_leaves_the_buttons_on_the_page() {
        stubSession.slots = ["a-very-long-slot-id-from-a-template-".repeat(8)];
        const editor = createTemporaryObject(editorComponent, testCase);
        const down = slotControl(editor, 0, "slotDown");
        waitForItemPolished(editor);
        tryVerify(() => down.mapToItem(editor, down.width, 0).x <= editor.width + 1);
    }

    function test_a_session_without_a_template_asks_nothing() {
        stubSession.templateFile = "";
        stubSession.availableSlots = [];
        const editor = createTemporaryObject(editorComponent, testCase);
        compare(stubAdmin.collage.reads, 0);
        compare(findChild(editor, "collageFields").visible, false);
        compare(findChild(editor, "noCollage").visible, false);
    }

    function test_each_problem_shows() {
        const editor = createTemporaryObject(editorComponent, testCase);
        editor.templateProblem = "die Vorlage";
        editor.slotsProblem = "die Fotos";
        compare(findChild(editor, "templateProblem").text, "die Vorlage");
        compare(findChild(editor, "slotsProblem").text, "die Fotos");
    }
}
