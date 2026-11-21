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
    name: "CameraPage"
    when: windowShown
    visible: true
    width: 900
    height: 600

    readonly property var fullList: [
        { id: "iso", label: "ISO", kind: 0, value: "100", choices: ["100", "200", "400"], readOnly: false },
        { id: "flash", label: "Blitz", kind: 1, value: "0", choices: [], readOnly: false },
        { id: "zoom", label: "Zoom", kind: 2, value: "2", choices: ["1", "2", "3"], readOnly: false },
        { id: "gain", label: "Verstärkung", kind: 2, value: "1.5", choices: [], readOnly: false },
        { id: "owner", label: "Besitzer", kind: 3, value: "Anna", choices: [], readOnly: false },
        { id: "date", label: "Datum", kind: 3, value: "2026", choices: [], readOnly: true },
        { id: "autofocus", label: "Autofokus", kind: 4, value: "", choices: [], readOnly: false }
    ]

    // Stands in for the admin view model and its camera model, and records what the page asks for.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property var fieldProblems: ({})
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property QtObject box: QtObject {
            property bool keepPhotosOnCamera: false
        }
        property QtObject camera: QtObject {
            property QtObject section: QtObject {
                property string label: "Kamera"
                property bool changed: false
                property bool busy: false
                property bool saving: false
                property bool waitsForGuests: false
                property var changedFields: []
                property var problems: []
                property var fieldProblems: ({})
                function apply() {}
                function discard() {}
            }
            property var settings: []
            property string problem: ""
            property bool keepingFails: false
            property int refreshes: 0
            property int focuses: 0
            property string appliedId: ""
            property string appliedValue: ""
            function refresh() {
                refreshes += 1;
            }
            function apply(id, value) {
                appliedId = id;
                appliedValue = value;
            }
            function focusNow() {
                focuses += 1;
            }
        }
    }

    QtObject {
        id: stubLiveView
        property var videoSink: "guest"
    }

    Component {
        id: pageComponent
        CameraPage {
            width: 900
            height: 600
            admin: stubAdmin
            liveView: stubLiveView
        }
    }

    // As the guest window does it, so the page has to hand the frames back to another Binding.
    QtObject {
        id: stubGuestLiveView
        property var videoSink
    }

    Item {
        id: guestScreen
    }

    Component {
        id: withGuestBinding
        Item {
            property alias page: guestPage
            Binding {
                target: stubGuestLiveView
                property: "videoSink"
                value: guestScreen
            }
            // Hidden at first, as in the menu, which stays closed until the admin opens it.
            CameraPage {
                id: guestPage
                visible: false
                width: 900
                height: 600
                admin: stubAdmin
                liveView: stubGuestLiveView
            }
        }
    }

    function init() {
        const camera = stubAdmin.camera;
        camera.settings = testCase.fullList;
        camera.problem = "";
        camera.refreshes = 0;
        camera.keepingFails = false;
        stubAdmin.box.keepPhotosOnCamera = false;
        camera.focuses = 0;
        camera.appliedId = "";
        camera.appliedValue = "";
        camera.section.changedFields = [];
        stubLiveView.videoSink = "guest";
    }

    // The save bar takes its room below the list, so a row further down is scrolled to, as the admin would.
    function rowControl(page, row, name) {
        const list = findChild(page, "settingList");
        tryVerify(() => list.itemAt(row) !== null);
        const item = list.itemAt(row);
        tryVerify(() => findChild(item, name) !== null);
        const flick = findChild(page, "settingScroll").contentItem;
        tryVerify(() => flick.contentHeight > 0);
        flick.contentY = Math.max(0, Math.min(item.y, flick.contentHeight - flick.height));
        return findChild(item, name);
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        compare(page.section, stubAdmin.camera.section);
        compare(page.title, "Kamera");
        compare(page.group, "Am Abend");
        compare(page.deviceKinds, [0]);
        compare(page.claims, ["camera"]);
        verify(!!findChild(page, "liveView"), "Object exists");
        verify(!!findChild(page, "keepingFails"), "Object exists");
        tryVerify(() => findChild(page, "saveBar").item !== null);
        const label = rowControl(page, 0, "settingLabel");
        compare(label.text, "ISO");
        compare(label.changed, false);
        stubAdmin.camera.section.changedFields = ["camera.iso"];
        compare(label.changed, true);
        compare(rowControl(page, 1, "settingLabel").changed, false);
    }

    function test_each_kind_gets_its_control() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        verify(!!rowControl(page, 0, "choice"), "Object exists");
        verify(!!rowControl(page, 1, "toggle"), "Object exists");
        verify(!!rowControl(page, 2, "range"), "Object exists");
        // Without steps a range can only be typed.
        verify(!!rowControl(page, 3, "text"), "Object exists");
        verify(!!rowControl(page, 4, "text"), "Object exists");
        verify(!!rowControl(page, 6, "action"), "Object exists");
    }

    function test_a_choice_goes_to_the_camera() {
        const page = createTemporaryObject(pageComponent, testCase);
        const combo = rowControl(page, 0, "choice");
        compare(combo.displayText, "100");
        mouseClick(combo);
        tryCompare(combo.popup, "opened", true);
        const entry = combo.popup.contentItem.itemAtIndex(2);
        verify(!!entry, "Object exists");
        mouseClick(entry);
        tryCompare(stubAdmin.camera, "appliedValue", "400");
        compare(stubAdmin.camera.appliedId, "iso");
    }

    function test_the_same_choice_asks_nothing() {
        const page = createTemporaryObject(pageComponent, testCase);
        const combo = rowControl(page, 0, "choice");
        mouseClick(combo);
        tryCompare(combo.popup, "opened", true);
        mouseClick(combo.popup.contentItem.itemAtIndex(0));
        tryCompare(combo.popup, "opened", false);
        compare(stubAdmin.camera.appliedId, "");
    }

    function test_a_value_outside_the_choices_still_shows() {
        const list = testCase.fullList.slice();
        list[0] = { id: "iso", label: "ISO", kind: 0, value: "Auto", choices: ["100", "200"], readOnly: false };
        stubAdmin.camera.settings = list;
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowControl(page, 0, "choice").displayText, "Auto");
    }

    function test_a_toggle_goes_to_the_camera() {
        const page = createTemporaryObject(pageComponent, testCase);
        const toggle = rowControl(page, 1, "toggle");
        compare(toggle.checked, false);
        mouseClick(toggle);
        tryCompare(stubAdmin.camera, "appliedValue", "1");
        compare(stubAdmin.camera.appliedId, "flash");
    }

    function test_a_range_goes_to_the_camera_once_it_is_let_go() {
        const page = createTemporaryObject(pageComponent, testCase);
        const slider = rowControl(page, 2, "range");
        compare(slider.value, 1);
        mousePress(slider, slider.width - 2, slider.height / 2);
        compare(stubAdmin.camera.appliedId, "");
        mouseRelease(slider, slider.width - 2, slider.height / 2);
        tryCompare(stubAdmin.camera, "appliedValue", "3");
        compare(stubAdmin.camera.appliedId, "zoom");
    }

    function test_typed_text_goes_to_the_camera_and_the_field_follows_it() {
        const page = createTemporaryObject(pageComponent, testCase);
        const field = rowControl(page, 4, "text");
        field.forceActiveFocus();
        keyClick(Qt.Key_End);
        keyClick(Qt.Key_X);
        keyClick(Qt.Key_Return);
        tryCompare(stubAdmin.camera, "appliedValue", "Annax");
        compare(stubAdmin.camera.appliedId, "owner");
        // The stub takes nothing, as a camera that refuses it, so the field shows what the camera has.
        compare(field.text, "Anna");
    }

    function test_a_read_only_setting_cannot_be_changed() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowControl(page, 5, "text").enabled, false);
        compare(rowControl(page, 4, "text").enabled, true);
    }

    function test_focus_goes_to_the_camera() {
        const page = createTemporaryObject(pageComponent, testCase);
        mouseClick(rowControl(page, 6, "action"));
        tryCompare(stubAdmin.camera, "focuses", 1);
    }

    function test_the_note_shows_only_for_a_camera_that_cannot_keep() {
        const page = createTemporaryObject(pageComponent, testCase);
        const note = findChild(page, "keepingFails");
        verify(!!note, "Object exists");
        compare(note.visible, false);
        stubAdmin.camera.keepingFails = true;
        compare(note.visible, true);
        compare(note.text, "Diese Kamera kann die Fotos nicht auf ihrer Speicherkarte behalten. Sie werden nach dem Laden gelöscht.");
        stubAdmin.camera.keepingFails = false;
        compare(note.visible, false);
    }

    function test_the_camera_can_be_asked_again() {
        const page = createTemporaryObject(pageComponent, testCase);
        const asked = stubAdmin.camera.refreshes;
        mouseClick(findChild(page, "refreshCamera"));
        tryCompare(stubAdmin.camera, "refreshes", asked + 1);
    }

    function test_the_page_shows_what_went_wrong() {
        stubAdmin.camera.settings = [];
        stubAdmin.camera.problem = "Die Kamera antwortet nicht";
        const page = createTemporaryObject(pageComponent, testCase);
        compare(findChild(page, "cameraProblem").text, "Die Kamera antwortet nicht");
        compare(findChild(page, "settingList").count, 0);
    }

    function test_the_guest_binding_gets_the_live_view_back() {
        const holder = createTemporaryObject(withGuestBinding, testCase);
        verify(!!holder, "Component exists");
        const video = findChild(holder.page, "liveView");
        tryCompare(stubGuestLiveView, "videoSink", guestScreen);
        holder.page.visible = true;
        tryCompare(stubGuestLiveView, "videoSink", video.videoSink);
        holder.page.visible = false;
        tryCompare(stubGuestLiveView, "videoSink", guestScreen);
        holder.page.visible = true;
        tryCompare(stubGuestLiveView, "videoSink", video.videoSink);
        holder.page.visible = false;
        tryCompare(stubGuestLiveView, "videoSink", guestScreen);
    }

    function test_a_new_list_shows_in_the_controls() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowControl(page, 4, "text").text, "Anna");
        const list = testCase.fullList.slice();
        list[4] = { id: "owner", label: "Besitzer", kind: 3, value: "Ben", choices: [], readOnly: false };
        stubAdmin.camera.settings = list;
        tryCompare(rowControl(page, 4, "text"), "text", "Ben");
    }

    function test_leaving_a_field_without_return_takes_the_text_back() {
        const page = createTemporaryObject(pageComponent, testCase);
        const field = rowControl(page, 4, "text");
        field.forceActiveFocus();
        keyClick(Qt.Key_End);
        keyClick(Qt.Key_X);
        compare(field.text, "Annax");
        rowControl(page, 3, "text").forceActiveFocus();
        compare(field.text, "Anna");
        compare(stubAdmin.camera.appliedId, "");
    }

    // A refresh may come while the admin types, and half a word must not reach the camera.
    function test_a_field_that_goes_with_its_row_sends_nothing() {
        const page = createTemporaryObject(pageComponent, testCase);
        const field = rowControl(page, 4, "text");
        field.forceActiveFocus();
        keyClick(Qt.Key_End);
        keyClick(Qt.Key_X);
        compare(field.text, "Annax");
        const list = testCase.fullList.slice();
        list[0] = { id: "iso", label: "ISO", kind: 0, value: "200", choices: ["100", "200", "400"], readOnly: false };
        stubAdmin.camera.settings = list;
        tryVerify(() => findChild(page, "settingList").itemAt(4) !== null);
        wait(0);
        compare(stubAdmin.camera.appliedId, "");
    }

    function test_a_tap_on_a_range_outside_its_steps_sends_nothing() {
        const list = testCase.fullList.slice();
        list[2] = { id: "zoom", label: "Zoom", kind: 2, value: "9", choices: ["1", "2", "3"], readOnly: false };
        stubAdmin.camera.settings = list;
        const page = createTemporaryObject(pageComponent, testCase);
        const slider = rowControl(page, 2, "range");
        mousePress(slider, 8, slider.height / 2);
        mouseRelease(slider, 8, slider.height / 2);
        compare(stubAdmin.camera.appliedId, "");
    }

    // The list lies on the window's overlay, where guests could still use it.
    function test_an_open_list_goes_with_the_page() {
        const page = createTemporaryObject(pageComponent, testCase);
        const combo = rowControl(page, 0, "choice");
        mouseClick(combo);
        tryCompare(combo.popup, "opened", true);
        page.visible = false;
        tryCompare(combo.popup, "visible", false);
    }

    function test_the_page_takes_the_live_view_only_while_it_shows() {
        const page = createTemporaryObject(pageComponent, testCase);
        const video = findChild(page, "liveView");
        verify(!!video, "Object exists");
        tryCompare(stubLiveView, "videoSink", video.videoSink);
        page.visible = false;
        tryCompare(stubLiveView, "videoSink", "guest");
        const asked = stubAdmin.camera.refreshes;
        page.visible = true;
        tryCompare(stubLiveView, "videoSink", video.videoSink);
        compare(stubAdmin.camera.refreshes, asked + 1);
    }
}
