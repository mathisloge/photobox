// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Admin

TestCase {
    id: testCase
    name: "PrinterPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model and its box draft with one printer and two paper sizes.
    QtObject {
        id: stubAdmin
        property var fieldProblems: ({})
        property QtObject box: QtObject {
            property bool printerEnabled: true
            property string printerDestination: ""
            property var printerQueues: [{ name: "selphy", description: "Canon SELPHY CP1500", isDefault: true }]
            property var paperSizes: [{ media: "postcard", label: "100 × 148 mm", borderless: false },
                                      { media: "postcard-borderless", label: "100 × 148 mm, randlos", borderless: true }]
            property string paperSize: ""
            property string printerProblem: ""
            property int refreshed: 0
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
        stubAdmin.box.printerEnabled = true;
        stubAdmin.box.printerDestination = "";
        stubAdmin.box.paperSize = "";
        stubAdmin.box.printerProblem = "";
    }

    function test_a_queue_from_the_list_becomes_the_printer() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        const queues = findChild(page, "queues");
        compare(queues.displayText, qsTr("Keiner gewählt"));
        // Activating the first entry is what a tap in the list does.
        queues.currentIndex = 0;
        queues.activated(0);
        tryCompare(stubAdmin.box, "printerDestination", "selphy");
        compare(queues.displayText, "Canon SELPHY CP1500");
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
        compare(paper.displayText, qsTr("Wie der Drucker es vorgibt"));
        paper.currentIndex = 1;
        paper.activated(1);
        tryCompare(stubAdmin.box, "paperSize", "postcard-borderless");
        compare(paper.displayText, "100 × 148 mm, randlos");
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
}
