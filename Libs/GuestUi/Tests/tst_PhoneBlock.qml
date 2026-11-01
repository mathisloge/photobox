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

    Component {
        id: blockComponent
        PhoneBlock {
            width: 420
        }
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
