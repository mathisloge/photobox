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
    name: "PrinterPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model and its box draft with one printer and two paper sizes.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property bool waitingForGuests: false
        property var problems: []
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property var fieldProblems: ({})
        property QtObject box: QtObject {
            property bool printerEnabled: true
            property string printerDestination: ""
            property var printerQueues: [{ name: "selphy", description: "Canon SELPHY CP1500", isDefault: true }]
            property var paperSizes: [{ media: "", label: "Wie der Drucker es vorgibt", borderless: false },
                                      { media: "postcard", label: "100 × 148 mm", borderless: false },
                                      { media: "postcard-borderless", label: "100 × 148 mm, randlos", borderless: true }]
            property string paperSize: ""
            property string printerProblem: ""
            property int refreshed: 0
            property QtObject printerSection: QtObject {
                property string label: "Drucker"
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
            function refreshPrinters() {
                refreshed += 1;
            }
            function choosePaper(media) {
                paperSize = media;
            }
        }
    }

    Component {
        id: pageComponent
        PrinterPage {
            width: 900
            height: 700
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.box.printerQueues = [{ name: "selphy", description: "Canon SELPHY CP1500", isDefault: true }];
        stubAdmin.box.printerEnabled = true;
        stubAdmin.box.printerDestination = "";
        stubAdmin.box.paperSize = "";
        stubAdmin.box.printerProblem = "";
        stubAdmin.box.printerSection.changedFields = [];
        stubAdmin.box.printerSection.fieldProblems = {};
        stubAdmin.fieldProblems = {};
    }

    // A pick in the popup, as a tap does it, so the bindings stay as they are.
    function pick(box, index) {
        box.popup.open();
        tryCompare(box.popup, "opened", true);
        const item = box.popup.contentItem.itemAtIndex(index);
        verify(!!item, "Object exists");
        mouseClick(item);
        tryCompare(box.popup, "opened", false);
    }

    function test_the_list_follows_the_chosen_printer() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        const queues = findChild(page, "queues");
        compare(queues.displayText, qsTr("Keiner gewählt"));
        stubAdmin.box.printerDestination = "selphy";
        compare(queues.currentIndex, 0);
        compare(queues.displayText, "Canon SELPHY CP1500");
    }

    function test_a_queue_from_the_list_becomes_the_printer() {
        const page = createTemporaryObject(pageComponent, testCase);
        pick(findChild(page, "queues"), 0);
        tryCompare(stubAdmin.box, "printerDestination", "selphy");
    }

    // A new list of the same length must not show a queue for a typed address.
    function test_a_typed_address_shows_no_queue_after_a_refresh() {
        const page = createTemporaryObject(pageComponent, testCase);
        const queues = findChild(page, "queues");
        stubAdmin.box.printerDestination = "ipp://drucker.local/ipp/print";
        stubAdmin.box.printerQueues = [{ name: "zebra", description: "Zebra ZD421", isDefault: true }];
        compare(queues.displayText, qsTr("Keiner gewählt"));
    }

    function test_an_address_can_be_typed() {
        const page = createTemporaryObject(pageComponent, testCase);
        const field = findChild(page, "printerDestination");
        field.text = "ipp://drucker.local/ipp/print";
        field.editingFinished();
        tryCompare(stubAdmin.box, "printerDestination", "ipp://drucker.local/ipp/print");
    }

    function test_a_paper_size_is_chosen_and_shown() {
        const page = createTemporaryObject(pageComponent, testCase);
        const paper = findChild(page, "paperSizes");
        compare(paper.displayText, "Wie der Drucker es vorgibt");
        pick(paper, 2);
        tryCompare(stubAdmin.box, "paperSize", "postcard-borderless");
        compare(paper.displayText, "100 × 148 mm, randlos");
        pick(paper, 0);
        tryCompare(stubAdmin.box, "paperSize", "");
    }

    function test_the_printer_s_reason_is_shown_as_it_comes() {
        stubAdmin.box.printerProblem = "The printer 'nope' <b>cannot</b> be reached";
        const page = createTemporaryObject(pageComponent, testCase);
        const problem = findChild(page, "printerProblem");
        compare(problem.visible, true);
        compare(problem.textFormat, Text.PlainText);
    }

    function test_switched_off_hides_the_fields() {
        stubAdmin.box.printerEnabled = false;
        const page = createTemporaryObject(pageComponent, testCase);
        compare(findChild(page, "printerFields").visible, false);
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(page.section, stubAdmin.box.printerSection);
        const bar = findChild(page, "saveBar");
        verify(!!bar, "saveBar");
        compare(bar.item.page, page);
        compare(bar.visible, true);
    }

    function test_a_changed_field_is_marked() {
        const page = createTemporaryObject(pageComponent, testCase);
        const markOf = name => findChild(findChild(page, name), "changedMark");
        compare(markOf("destinationLabel").visible, false);
        stubAdmin.box.printerSection.changedFields = ["printer.destination"];
        compare(markOf("destinationLabel").visible, true);
        compare(markOf("paperLabel").visible, false);
    }

    // The section's answer comes first, because the menu's own problems are older than the page's last save.
    function test_a_problem_of_the_save_shows_at_its_field() {
        stubAdmin.fieldProblems = { "printer.destination": "alt" };
        const page = createTemporaryObject(pageComponent, testCase);
        const problem = findChild(page, "destinationProblem");
        compare(problem.text, "alt");
        stubAdmin.box.printerSection.fieldProblems = { "printer.destination": "must not be empty" };
        compare(problem.text, "must not be empty");
        compare(problem.visible, true);
    }
}
