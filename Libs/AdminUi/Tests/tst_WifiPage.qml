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
    name: "WifiPage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model and its box draft.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property QtObject status: QtObject {
            property var errorKinds: []
        }
        property var fieldProblems: ({})
        property QtObject box: QtObject {
            property QtObject networkSection: QtObject {
                property string label: "WLAN & Download"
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
            property bool wifiEnabled: false
            property string wifiSsid: ""
            property string wifiPassword: ""
            property bool downloadEnabled: true
            property string downloadAddress: ""
            property int downloadPort: 8080
            property var addresses: [{ interface: "eth0", ipv4: "192.168.4.1" }]
            property int refreshed: 0
            function refreshAddresses() {
                refreshed += 1;
            }
            function useAddress(ipv4) {
                downloadAddress = "http://" + ipv4 + ":" + downloadPort;
            }
        }
    }

    Component {
        id: pageComponent
        WifiPage {
            width: 900
            height: 700
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.box.wifiEnabled = false;
        stubAdmin.box.downloadAddress = "";
        stubAdmin.fieldProblems = {};
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(page.section, stubAdmin.box.networkSection);
        compare(page.deviceKinds, [5]);
        compare(page.claims, ["wifi", "phone_download"]);
    }

    function test_the_switch_shows_the_wifi_fields() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        const fields = findChild(page, "wifiFields");
        compare(fields.visible, false);
        mouseClick(findChild(page, "wifiEnabled"));
        tryCompare(stubAdmin.box, "wifiEnabled", true);
        tryCompare(fields, "visible", true);
    }

    function test_an_address_from_the_list_fills_the_field() {
        const page = createTemporaryObject(pageComponent, testCase);
        const address = findChild(page, "address");
        verify(!!address, "Object exists");
        compare(address.text, "192.168.4.1 (eth0)");
        mouseClick(address);
        tryCompare(stubAdmin.box, "downloadAddress", "http://192.168.4.1:8080");
        compare(findChild(page, "downloadAddress").text, "http://192.168.4.1:8080");
    }

    // A port is no amount, so 8080 must not read "8.080" in a German locale.
    function test_the_port_shows_its_plain_digits() {
        const page = createTemporaryObject(pageComponent, testCase);
        const port = findChild(page, "downloadPort");
        verify(!!port, "Object exists");
        // Qt brings its own locale data, so this holds on a machine without a German locale too.
        port.locale = Qt.locale("de_DE");
        compare(port.displayText, "8080");
    }

    function test_a_field_shows_its_problem() {
        stubAdmin.fieldProblems = { "phone_download.address": "must start with http://" };
        const page = createTemporaryObject(pageComponent, testCase);
        const fields = findChild(page, "downloadFields");
        let found = false;
        for (let i = 0; i < fields.children.length; ++i) {
            if (fields.children[i].text === "must start with http://")
                found = fields.children[i].visible;
        }
        compare(found, true);
    }
}
