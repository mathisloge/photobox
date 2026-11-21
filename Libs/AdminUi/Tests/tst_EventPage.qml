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
    name: "EventPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model with two events.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property bool replaceBroken: false
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property var fieldProblems: ({})
        property url stickFolder: "file:///media"
        property bool importing: false
        signal imported(string relative_path, int place)
        signal importFailed(string message)
        function importFile(file, place) {}
        property QtObject event: QtObject {
            property string name: "Hochzeit"
            property string date: "2026-11-14"
            property int countdown: 3
            property int previewDuration: 6
            property int printConfirmDelay: 5
            property int downloadDuration: 45
            property int shotPreviewDuration: 2
            property int nextShotTimeout: 60
            property int captureTimeout: 15
            property color paperColor: "#f2e9dc"
            property color inkColor: "#2b1d17"
            property color accentColor: "#c2185b"
            property string titleFont: ""
        }
        property var events: [{ id: "fest", name: "Fest", date: "" }, { id: "hochzeit", name: "Hochzeit", date: "2026-11-14" }]
        property string currentEvent: "hochzeit"
        property string switchedTo: ""
        function switchEvent(id, replace) {
            switchedTo = id;
        }
        function createEvent(name, date, replace) {}
    }

    Component {
        id: pageComponent
        EventPage {
            width: 900
            height: 700
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.currentEvent = "hochzeit";
        stubAdmin.fieldProblems = {};
        stubAdmin.switchedTo = "";
    }

    function test_the_list_starts_on_the_running_event_and_follows_it() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        const events = findChild(page, "events");
        compare(events.displayText, "Hochzeit (2026-11-14)");
        compare(findChild(page, "switchEvent").enabled, false);
        stubAdmin.currentEvent = "fest";
        compare(events.displayText, "Fest");
    }

    function test_a_picked_event_can_be_switched_to() {
        const page = createTemporaryObject(pageComponent, testCase);
        const events = findChild(page, "events");
        events.currentIndex = 0;
        const switchButton = findChild(page, "switchEvent");
        compare(switchButton.enabled, true);
        // The page is longer than the screen, so the admin scrolls down to this.
        const flickable = findChild(page, "pageFlickable");
        waitForItemPolished(page);
        flickable.contentY = flickable.contentHeight - flickable.height;
        waitForItemPolished(page);
        mouseClick(switchButton);
        tryCompare(stubAdmin, "switchedTo", "fest");
    }

    function test_each_field_shows_its_own_problem() {
        stubAdmin.fieldProblems = { countdown: "must be at most 60 seconds" };
        const page = createTemporaryObject(pageComponent, testCase);
        const countdown = findChild(page, "countdownProblem");
        compare(countdown.text, "must be at most 60 seconds");
        compare(countdown.visible, true);
        compare(findChild(page, "dateProblem").visible, false);
        stubAdmin.fieldProblems = { date: "must be a date like 2026-11-14" };
        compare(countdown.visible, false);
        compare(findChild(page, "dateProblem").text, "must be a date like 2026-11-14");
    }

    function test_the_other_timings_write_their_properties_data() {
        return [{ tag: "download", name: "downloadDuration" }, { tag: "shot", name: "shotPreviewDuration" }, { tag: "next", name: "nextShotTimeout" }, { tag: "capture", name: "captureTimeout" }];
    }

    function test_the_other_timings_write_their_properties(data) {
        const page = createTemporaryObject(pageComponent, testCase);
        const box = findChild(page, data.name);
        verify(!!box, "Object exists");
        const before = stubAdmin.event[data.name];
        compare(box.value, before);
        box.value = before + 1;
        box.valueModified();
        compare(stubAdmin.event[data.name], before + 1);
        stubAdmin.event[data.name] = before;
    }
}
