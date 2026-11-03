// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "Presentation"
    when: windowShown
    visible: true
    width: 1280
    height: 720

    readonly property string pixel: "image://qr/c2hvdCAx"
    // "HELLO" as base64url, which the test's QR provider draws as a 21 module code.
    readonly property string helloCode: "image://qr/SEVMTE8"

    QtObject {
        id: stubGuest
        property string previewSource: ""
        property var stackedShots: []
        property var slotBoxes: []
        property bool printOffered: false
        property bool phoneOffered: false
        property bool sessionBuzzer: false
        property int copies: 0
        property int maxCopies: 4
        property bool printSent: false
        property int printConfirmMs: 4000
        property string wifiQrSource: ""
        property string downloadQrSource: ""
        property string downloadUrl: ""
        property int nextRoundMs: 20000
        property int nextRoundRevision: 1
        property int presses: 0

        function press() {
            ++presses;
        }
    }

    QtObject {
        id: stubTheme
        property color paper: "#f2e9dc"
        property color ink: "#4a3328"
        property color accent: "#c2185b"
        property string titleFamily: ""
    }

    Component {
        id: presentationComponent
        Presentation {
            guest: stubGuest
            theme: stubTheme
        }
    }

    function init() {
        stubGuest.previewSource = pixel;
        stubGuest.printOffered = false;
        stubGuest.phoneOffered = false;
        stubGuest.copies = 0;
        stubGuest.wifiQrSource = "";
        stubGuest.downloadQrSource = helloCode;
        stubGuest.downloadUrl = "";
        stubGuest.presses = 0;
    }

    function create(size) {
        return createTemporaryObject(presentationComponent, testCase, { width: size.width, height: size.height });
    }

    function verifyOnScreen(screen, item) {
        const corner = item.mapToItem(screen, 0, 0);
        verify(corner.x >= 0);
        verify(corner.y >= 0);
        verify(corner.x + item.width <= screen.width);
        verify(corner.y + item.height <= screen.height);
    }

    function test_the_result_lies_tilted_on_white_paper() {
        const screen = create({ width: 1280, height: 720 });
        const sheet = findChild(screen, "resultSheet");
        tryCompare(sheet, "visible", true);
        compare(sheet.rotation, -1.5);
        verify(sheet.width > findChild(screen, "resultPicture").paintedWidth);
    }

    function test_without_blocks_the_result_takes_the_room() {
        const screen = create({ width: 1280, height: 720 });
        compare(findChild(screen, "printBlock").visible, false);
        compare(findChild(screen, "phoneBlock").visible, false);
        const alone = findChild(screen, "resultPicture").width;
        verify(alone > 1280 * 0.9);
        stubGuest.printOffered = true;
        verify(findChild(screen, "resultPicture").width < alone);
    }

    function test_only_the_print_block() {
        stubGuest.printOffered = true;
        const screen = create({ width: 1280, height: 720 });
        verify(findChild(screen, "printBlock").visible);
        compare(findChild(screen, "phoneBlock").visible, false);
        compare(findChild(screen, "printFirstStep").text, "1");
        compare(findChild(screen, "printSecondStep").text, "2");
    }

    function test_only_the_phone_block() {
        stubGuest.phoneOffered = true;
        stubGuest.wifiQrSource = helloCode;
        const screen = create({ width: 1280, height: 720 });
        compare(findChild(screen, "printBlock").visible, false);
        verify(findChild(screen, "phoneBlock").visible);
        compare(findChild(findChild(screen, "wifiCode"), "codeNumber").text, "1");
        compare(findChild(findChild(screen, "downloadCode"), "codeNumber").text, "2");
    }

    function test_both_blocks_count_from_one() {
        stubGuest.printOffered = true;
        stubGuest.phoneOffered = true;
        stubGuest.wifiQrSource = helloCode;
        const screen = create({ width: 1280, height: 720 });
        compare(findChild(screen, "printFirstStep").text, "1");
        compare(findChild(findChild(screen, "wifiCode"), "codeNumber").text, "1");
    }

    function test_nothing_runs_off_the_screen_data() {
        return [
            { tag: "720p", width: 1280, height: 720 },
            { tag: "1080p", width: 1920, height: 1080 }
        ];
    }

    function test_nothing_runs_off_the_screen(data) {
        stubGuest.printOffered = true;
        stubGuest.phoneOffered = true;
        stubGuest.wifiQrSource = helloCode;
        stubGuest.downloadUrl = "http://photobox-box.local:8080/d/0123456789abcdef0123456789abcdef/";
        stubGuest.copies = 2;
        const screen = create(data);
        const code = findChild(findChild(screen, "downloadCode"), "codeImage");
        tryCompare(code, "status", Image.Ready);
        waitForRendering(screen);
        for (const name of ["printBlock", "phoneBlock", "downloadUrl", "nextRoundNote", "codeImage"])
            verifyOnScreen(screen, findChild(screen, name));
        // Phones must still be able to read the code.
        verify(code.width >= data.height * 0.2);
        const print = findChild(screen, "printBlock");
        const phone = findChild(screen, "phoneBlock");
        verify(print.mapToItem(screen, 0, 0).y + print.height <= phone.mapToItem(screen, 0, 0).y);
    }

    function test_a_tap_on_the_print_block_asks_for_a_copy() {
        stubGuest.printOffered = true;
        const screen = create({ width: 1280, height: 720 });
        waitForRendering(screen);
        mouseClick(findChild(screen, "printBlock"));
        tryCompare(stubGuest, "presses", 1);
    }

    function test_hidden_it_loads_nothing() {
        const screen = create({ width: 1280, height: 720 });
        verify(findChild(screen, "resultPicture").source.toString() !== "");
        screen.visible = false;
        compare(findChild(screen, "resultPicture").source.toString(), "");
    }

    function test_a_result_that_is_gone_leaves_no_empty_sheet() {
        ignoreWarning(new RegExp("Cannot open"));
        stubGuest.previewSource = "file:///does/not/exist.jpg";
        const screen = create({ width: 1280, height: 720 });
        tryCompare(findChild(screen, "resultPicture"), "status", Image.Error);
        compare(findChild(screen, "resultSheet").visible, false);
    }

    function test_a_block_that_comes_does_not_load_the_result_anew() {
        const screen = create({ width: 1280, height: 720 });
        const picture = findChild(screen, "resultPicture");
        tryCompare(picture, "status", Image.Ready);
        stubGuest.printOffered = true;
        compare(picture.status, Image.Ready);
        verify(findChild(screen, "resultSheet").visible);
    }

    function test_the_result_leaves_room_for_the_note() {
        const screen = create({ width: 1280, height: 720 });
        const picture = findChild(screen, "resultPicture");
        const note = findChild(screen, "nextRoundNote");
        verify(picture.y + picture.height <= note.y);
    }

    function test_the_print_step_follows_the_buzzer_of_this_session() {
        stubGuest.printOffered = true;
        stubGuest.sessionBuzzer = false;
        const screen = create({ width: 1280, height: 720 });
        const step = findChild(screen, "printFirstStepText");
        verify(step.text.indexOf("Buzzer") < 0);
        stubGuest.sessionBuzzer = true;
        verify(step.text.indexOf("Buzzer") >= 0);
        stubGuest.sessionBuzzer = false;
    }

    function test_a_collage_gets_its_shots_and_a_single_photo_does_not() {
        const screen = create({ width: 1280, height: 720 });
        const overlay = findChild(screen, "shotsOverResult");
        tryCompare(findChild(screen, "resultSheet"), "visible", true);
        compare(overlay.looping, false);
        stubGuest.stackedShots = [pixel, helloCode];
        stubGuest.slotBoxes = [{ x: 0, y: 0, width: 0.5, height: 1 }, { x: 0.5, y: 0, width: 0.5, height: 1 }];
        verify(overlay.looping);
        stubGuest.stackedShots = [];
        stubGuest.slotBoxes = [];
        compare(overlay.looping, false);
    }

    function test_the_time_to_the_next_round_shows() {
        const screen = create({ width: 1280, height: 720 });
        compare(findChild(screen, "nextRoundNote").text, "Nächste Runde in 20 s");
    }
}
