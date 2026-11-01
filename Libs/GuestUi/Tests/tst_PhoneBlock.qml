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
        compare(findChild(wifi, "codeNumber").text, "1");
        compare(findChild(download, "codeNumber").text, "2");
        verify(findChild(download, "codeNumber").visible);
        compare(findChild(block, "downloadUrl").text, "http://box/d/x/");
    }

    function test_one_plain_code_without_wifi() {
        const block = createTemporaryObject(blockComponent, testCase, { downloadSource: helloCode });
        verify(!findChild(block, "wifiCode").visible);
        verify(!findChild(findChild(block, "downloadCode"), "codeNumber").visible);
    }

    function test_the_code_is_drawn_from_the_core() {
        const block = createTemporaryObject(blockComponent, testCase, { downloadSource: helloCode });
        const image = findChild(findChild(block, "downloadCode"), "codeImage");
        tryCompare(image, "status", Image.Ready);
        // 21 modules and a border of 4 on each side.
        compare(image.implicitWidth, 29);
    }
}
