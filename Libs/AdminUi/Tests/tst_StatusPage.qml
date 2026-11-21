// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Qt.labs.StyleKit
import Photobox.Admin

TestCase {
    id: testCase
    StyleKit.style: PhotoboxStyle {
        id: look
    }
    name: "StatusPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    StubAdmin {
        id: stubAdmin
    }

    Component {
        id: pageComponent
        StatusPage {
            anchors.fill: parent
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.guestWarnings = [];
        stubAdmin.status.clear();
        stubAdmin.logReads = 0;
        stubAdmin.logLines = [];
        stubAdmin.touches = 0;
    }

    function makePage() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(page);
        return page;
    }

    function cards(page) {
        const found = [];
        const scan = item => {
            for (const child of item.children) {
                if (child.objectName === "guestWarning")
                    found.push(child);
                scan(child);
            }
        };
        scan(page);
        return found;
    }

    function test_guest_warnings_show_with_their_hints() {
        stubAdmin.guestWarnings = [
            { id: "cups.no-paper", text: "Kein Papier", hint: "Papier einlegen." },
            { id: "storage.low-space", text: "Speicher voll", hint: "" }
        ];
        const page = makePage();
        const found = cards(page);
        compare(found.length, 2);
        compare(found[0].text, "Kein Papier");
        compare(found[0].hint, "Papier einlegen.");
        compare(found[1].text, "Speicher voll");
        compare(findChild(page, "noGuestWarning").visible, false);
    }

    function test_no_warning_says_so() {
        const page = makePage();
        compare(cards(page).length, 0);
        const note = findChild(page, "noGuestWarning");
        verify(note.visible);
        compare(note.text, "Die Gäste sehen gerade keine Warnung.");
    }

    function test_a_device_row_shows_its_detail() {
        stubAdmin.status.append({ name: "camera", kind: 0, health: 2, detail: "Kamera aus- und wieder einschalten. Die Box findet sie danach von selbst." });
        const page = makePage();
        const list = findChild(page, "statusList");
        tryCompare(list, "count", 1);
        const detail = findChild(list, "rowDetail");
        verify(detail);
        compare(detail.text, "Kamera aus- und wieder einschalten. Die Box findet sie danach von selbst.");
    }

    // Each row reads as a small dot, the device's plain name and how it is doing, never as the box's ids.
    function test_a_device_row_shows_a_small_dot_a_plain_name_and_its_state() {
        stubAdmin.status.append({ name: "camera", kind: 0, health: 1, detail: "" });
        stubAdmin.status.append({ name: "phone_download", kind: 5, health: 0, detail: "" });
        stubAdmin.status.append({ name: "nas", kind: 2, health: 2, detail: "Keine Verbindung" });
        const page = makePage();
        const list = findChild(page, "statusList");
        tryCompare(list, "count", 3);
        const expected = [["Kamera", "verbunden"], ["Handy-Download", "verbindet …"], ["Speicherziel „nas“", "Fehler"]];
        for (let row = 0; row < 3; ++row) {
            waitForItemPolished(list);
            const item = list.itemAtIndex(row);
            const dot = findChild(item, "healthDot");
            verify(dot.width > 0 && dot.width <= 20, `dot ${row} is ${dot.width} wide`);
            verify(dot.height > 0 && dot.height <= 20, `dot ${row} is ${dot.height} high`);
            compare(findChild(item, "rowName").text, expected[row][0]);
            compare(findChild(item, "rowState").text, expected[row][1]);
        }
        compare(findChild(list.itemAtIndex(2), "rowDetail").text, "Keine Verbindung");
    }

    function test_the_log_opens_full_screen() {
        const page = makePage();
        const logView = findChild(page, "logView");
        verify(!logView.visible);
        mouseClick(findChild(page, "showLog"));
        tryVerify(() => logView.visible);
        compare(logView.width, testCase.Window.window.width);
        mouseClick(findChild(logView, "closeLog"));
        tryVerify(() => !logView.visible);
    }

    function test_the_log_is_read_only_while_it_shows() {
        const page = makePage();
        wait(100);
        compare(stubAdmin.logReads, 0);
        mouseClick(findChild(page, "showLog"));
        tryVerify(() => stubAdmin.logReads > 0);
        mouseClick(findChild(findChild(page, "logView"), "closeLog"));
        tryVerify(() => !findChild(page, "logView").visible);
        const reads = stubAdmin.logReads;
        wait(2300);
        compare(stubAdmin.logReads, reads);
    }

    function openLog(page) {
        const logView = findChild(page, "logView");
        mouseClick(findChild(page, "showLog"));
        tryVerify(() => logView.opened);
        return logView;
    }

    function logLine(logView, row) {
        const log = findChild(logView, "log");
        waitForItemPolished(log);
        tryVerify(() => log.itemAtIndex(row) !== null);
        return log.itemAtIndex(row);
    }

    // The staff reads the time and the message. The thread, the source line and the logger are for developers.
    function test_a_log_line_shows_its_time_and_message_with_a_mark_for_its_level() {
        stubAdmin.logLines = ["12:34:56.123456789 [4711] AdminViewModel.cpp:512        LOG_WARNING   admin        Der Drucker fehlt",
                              "12:35:01.000000001 [4712] Storage.cpp:88                LOG_ERROR     storage      Stick voll",
                              "12:35:02.000000001 [4712] Box.cpp:7                     LOG_INFO      root         Bereit"];
        const page = makePage();
        const logView = openLog(page);
        const warning = logLine(logView, 0);
        compare(findChild(warning, "logTime").text, "12:34:56");
        compare(findChild(warning, "logMessage").text, "Der Drucker fehlt");
        verify(Qt.colorEqual(findChild(warning, "logMark").color, look.accent));
        verify(Qt.colorEqual(findChild(logLine(logView, 1), "logMark").color, look.alarm));
        compare(findChild(logLine(logView, 2), "logMark").color.a, 0);
        for (let row = 0; row < 3; ++row) {
            const shown = findChild(logLine(logView, row), "logTime").text + " " + findChild(logLine(logView, row), "logMessage").text;
            verify(!shown.includes("["), shown);
            verify(!/\.cpp:\d+/.test(shown), shown);
            verify(!shown.includes("LOG_"), shown);
        }
    }

    // A line in another form is shown as it is, so nothing of it is lost.
    function test_a_log_line_in_another_form_shows_whole() {
        stubAdmin.logLines = ["etwas ganz anderes"];
        const logView = openLog(makePage());
        compare(findChild(logLine(logView, 0), "logMessage").text, "etwas ganz anderes");
    }

    // The log lies outside the menu's own watcher, and reading it must keep the menu open.
    function test_reading_the_log_counts_as_a_touch() {
        stubAdmin.logLines = ["12:34:56.123456789 [4711] Box.cpp:7     LOG_INFO      root         Bereit"];
        const logView = openLog(makePage());
        const before = stubAdmin.touches;
        mouseClick(findChild(logView, "log"));
        verify(stubAdmin.touches > before);
    }

    function test_the_log_uses_the_menu_font() {
        const logView = openLog(makePage());
        compare(logView.font.pixelSize, 20);
        compare(findChild(logView, "closeLog").font.pixelSize, 20);
    }
}
