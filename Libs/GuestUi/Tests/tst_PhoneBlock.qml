// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Guest

TestCase {
    id: testCase
    name: "PhoneBlock"
    when: windowShown
    // TestCase is invisible by default, which would hide everything created in it.
    visible: true
    width: 600
    height: 600

    // "HELLO" as base64url, which the test's QR provider draws as a 21 module code.
    readonly property string helloCode: "image://qr/SEVMTE8"

    QtObject {
        id: stubTheme
        property color paper: "#f2e9dc"
        property color ink: "#4a3328"
        property color accent: "#c2185b"
        property string titleFamily: ""
    }

    Component {
        id: blockComponent
        PhoneBlock {
            width: 420
            theme: stubTheme
        }
    }

    // The two blocks as they lie on the presentation at 1280 x 720.
    Component {
        id: bothComponent
        Column {
            property alias printPart: printBlock
            property alias phonePart: phoneBlock

            width: 460
            spacing: 24

            PrintBlock {
                id: printBlock
                width: parent.width
                theme: stubTheme
                maxCopies: 4
                confirmMs: 4000
            }

            PhoneBlock {
                id: phoneBlock
                width: parent.width
                theme: stubTheme
                maxHeight: 650 - printBlock.height - parent.spacing
                wifiSource: testCase.helloCode
                downloadSource: testCase.helloCode
            }
        }
    }

    function test_the_codes_keep_their_size_while_copies_are_counted() {
        const both = createTemporaryObject(bothComponent, testCase);
        const image = findChild(findChild(both.phonePart, "downloadCode"), "codeImage");
        tryCompare(image, "status", Image.Ready);
        const size = image.width;
        both.printPart.copies = 1;
        compare(image.width, size);
        both.printPart.copies = 4;
        compare(image.width, size);
        both.printPart.sent = true;
        compare(image.width, size);
    }

    function test_an_address_with_markup_is_shown_as_text() {
        const block = createTemporaryObject(blockComponent, testCase, { downloadSource: helloCode, downloadUrl: "<b>box</b>" });
        compare(findChild(block, "downloadUrl").textFormat, Text.PlainText);
    }

    function test_two_numbered_codes_with_wifi() {
        const block = createTemporaryObject(blockComponent, testCase, {
            wifiSource: helloCode,
            downloadSource: helloCode,
            downloadUrl: "http://box/d/x/"
        });
        const wifi = findChild(block, "wifiCode");
        const download = findChild(block, "downloadCode");
        verify(wifi.visible);
        verify(download.visible);
        compare(findChild(wifi, "codeNumber").text, "1");
        compare(findChild(download, "codeNumber").text, "2");
        verify(findChild(download, "codeNumber").visible);
        compare(findChild(block, "downloadUrl").text, "http://box/d/x/");
    }

    function test_one_plain_code_without_wifi() {
        const block = createTemporaryObject(blockComponent, testCase, { downloadSource: helloCode });
        verify(!findChild(block, "wifiCode").visible);
        const download = findChild(block, "downloadCode");
        verify(download.visible);
        verify(findChild(download, "codeImage").visible);
        verify(!findChild(download, "codeNumber").visible);
    }

    function test_fits_next_to_the_print_block() {
        // The right third of a 1280x720 window, with the print block above taking 300 px.
        const block = createTemporaryObject(blockComponent, testCase, {
            width: 362,
            maxHeight: 720 - 64 - 300 - 24,
            wifiSource: helloCode,
            downloadSource: helloCode,
            downloadUrl: "http://photobox-box.local:8080/d/0123456789abcdef0123456789abcdef/"
        });
        const image = findChild(findChild(block, "downloadCode"), "codeImage");
        tryCompare(image, "status", Image.Ready);
        // The column lays out again once the code has loaded and taken its size.
        tryVerify(() => block.height <= block.maxHeight, 1000, "the block is " + block.height + " px tall");
        // Whole pixels per module, so the code stays sharp.
        compare(image.width % image.implicitWidth, 0);
        verify(image.width >= image.implicitWidth * 3, "the code is only " + image.width + " px");
    }

    function test_the_code_is_drawn_from_the_core() {
        const block = createTemporaryObject(blockComponent, testCase, { downloadSource: helloCode });
        const image = findChild(findChild(block, "downloadCode"), "codeImage");
        tryCompare(image, "status", Image.Ready);
        // 21 modules and a border of 4 on each side.
        compare(image.implicitWidth, 29);
    }
}
