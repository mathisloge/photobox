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
    name: "TimingPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model and the event's timings.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property var fieldProblems: ({})
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property QtObject event: QtObject {
            property int countdown: 3
            property int previewDuration: 6
            property int printConfirmDelay: 5
            property int downloadDuration: 45
            property int shotPreviewDuration: 2
            property int nextShotTimeout: 60
            property int captureTimeout: 15
            property QtObject timingSection: QtObject {
                property string label: "Ablauf"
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
        id: pageComponent
        TimingPage {
            width: 900
            height: 700
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.fieldProblems = {};
        stubAdmin.event.timingSection.changedFields = [];
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        compare(page.section, stubAdmin.event.timingSection);
        compare(page.title, "Ablauf");
        compare(page.group, "Vorbereitung");
        compare(page.claims, ["countdown", "preview_duration", "print_confirm_delay", "download_duration",
                              "shot_preview_duration", "next_shot_timeout", "capture_timeout"]);
        compare(findChild(page, "saveBar").active, true);
        const label = findChild(page, "countdownLabel");
        compare(label.changed, false);
        stubAdmin.event.timingSection.changedFields = ["countdown"];
        compare(label.changed, true);
    }

    function test_the_timings_write_their_properties_data() {
        return [{ tag: "countdown", name: "countdown" }, { tag: "preview", name: "previewDuration" },
                { tag: "print", name: "printConfirmDelay" }, { tag: "download", name: "downloadDuration" },
                { tag: "shot", name: "shotPreviewDuration" }, { tag: "next", name: "nextShotTimeout" },
                { tag: "capture", name: "captureTimeout" }];
    }

    function test_the_timings_write_their_properties(data) {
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

    function test_each_field_shows_its_own_problem() {
        stubAdmin.fieldProblems = { countdown: "must be at most 60 seconds" };
        const page = createTemporaryObject(pageComponent, testCase);
        const countdown = findChild(page, "countdownProblem");
        compare(countdown.text, "must be at most 60 seconds");
        compare(countdown.visible, true);
        const capture = findChild(page, "capture_timeoutProblem");
        compare(capture.visible, false);
        stubAdmin.fieldProblems = { capture_timeout: "must be at least 1 second" };
        compare(countdown.visible, false);
        compare(capture.text, "must be at least 1 second");
    }
}
