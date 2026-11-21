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
    name: "BoxPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model and its box draft.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property bool pinSet: true
        property var problems: []
        property var fieldProblems: ({})
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property QtObject box: QtObject {
            property bool keepPhotosOnCamera: false
            property QtObject boxSection: QtObject {
                property string label: "Box"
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
        }
    }

    // Stands in for the overlay, which opens the new PIN popup.
    QtObject {
        id: stubMenu
        property int pinAsked: 0
        function askNewPin() {
            pinAsked += 1;
        }
    }

    Component {
        id: pageComponent
        BoxPage {
            width: 900
            height: 700
            admin: stubAdmin
            menu: stubMenu
        }
    }

    function init() {
        stubAdmin.box.keepPhotosOnCamera = false;
        stubAdmin.box.boxSection.changedFields = [];
        stubAdmin.pinSet = true;
        stubMenu.pinAsked = 0;
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(page.section, stubAdmin.box.boxSection);
        compare(page.title, "Box");
        compare(page.group, "Vorbereitung");
        compare(page.claims, ["keep_photos_on_camera", "admin_pin"]);
        compare(page.deviceKinds, []);
    }

    function test_the_keep_switch_edits_the_box() {
        const page = createTemporaryObject(pageComponent, testCase);
        const keep = findChild(page, "keepPhotosOnCamera");
        verify(!!keep, "Object exists");
        compare(keep.checked, false);
        mouseClick(keep);
        compare(stubAdmin.box.keepPhotosOnCamera, true);
        mouseClick(keep);
        compare(stubAdmin.box.keepPhotosOnCamera, false);
    }

    function test_the_caption_marks_an_unsaved_keep_edit() {
        const page = createTemporaryObject(pageComponent, testCase);
        const label = findChild(page, "keepLabel");
        compare(label.text, "Fotos auf der Kamera behalten");
        compare(label.changed, false);
        stubAdmin.box.boxSection.changedFields = ["keep_photos_on_camera"];
        compare(label.changed, true);
    }

    // A separator would get a control's box from the style and look like an empty field.
    function test_the_parts_are_divided_by_a_thin_line() {
        const page = createTemporaryObject(pageComponent, testCase);
        const divider = findChild(page, "divider");
        verify(!!divider, "Object exists");
        tryVerify(() => divider.width > 0);
        verify(divider.height <= 2, "the line is " + divider.height + " high");
    }

    function test_change_pin_asks_for_a_new_one() {
        const page = createTemporaryObject(pageComponent, testCase);
        const button = findChild(page, "changePin");
        verify(!!button, "Object exists");
        compare(button.text, "PIN ändern");
        mouseClick(button);
        compare(stubMenu.pinAsked, 1);
        stubAdmin.pinSet = false;
        compare(button.text, "PIN festlegen");
    }
}
