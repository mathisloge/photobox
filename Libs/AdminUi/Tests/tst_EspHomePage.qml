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
    name: "EspHomePage"
    when: windowShown
    visible: true
    width: 900
    height: 600

    // Stands in for the admin view model, with the roles and calls of the ESPHome model and the status by name.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property var fieldProblems: ({})
        property QtObject status: QtObject {
            property var peripheralHealth: ({ "buzzer-1": 1, "licht": 2 })
            property var errorKinds: []
        }
        property ListModel sessions: ListModel {
            property var users: []
            function sessionsUsing(buzzerId) {
                return users;
            }
        }
        property QtObject box: QtObject {
            property QtObject buzzerSection: QtObject {
                property string label: "Buzzer & Licht"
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
            property ListModel esphome: ListModel {
                property int lastKind: -1
                property bool hasLight: false
                function add(kind) {
                    lastKind = kind;
                    append({ deviceId: "neu", kind: kind, url: "http://", saved: false });
                }
            }
        }
    }

    Component {
        id: pageComponent
        EspHomePage {
            width: 900
            height: 600
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.fieldProblems = {};
        stubAdmin.sessions.users = [];
        const devices = stubAdmin.box.esphome;
        devices.lastKind = -1;
        devices.hasLight = false;
        devices.clear();
        devices.append({ deviceId: "buzzer-1", kind: 0, url: "http://a.local", saved: true });
        devices.append({ deviceId: "licht", kind: 1, url: "http://b.local", saved: true });
        devices.append({ deviceId: "buzzer-2", kind: 0, url: "http://c.local", saved: false });
    }

    function rowChild(page, row, name) {
        const list = findChild(page, "deviceList");
        waitForItemPolished(list);
        tryVerify(() => list.itemAtIndex(row) !== null);
        const child = findChild(list.itemAtIndex(row), name);
        verify(!!child, "Object exists");
        return child;
    }

    function test_rows_show_their_health_by_name() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        verify(Qt.colorEqual(rowChild(page, 0, "healthDot").color, "green"));
        verify(Qt.colorEqual(rowChild(page, 1, "healthDot").color, "red"));
        // The box has not been told about this one yet.
        verify(Qt.colorEqual(rowChild(page, 2, "healthDot").color, "grey"));
    }

    function test_adding_asks_for_the_kind() {
        const page = createTemporaryObject(pageComponent, testCase);
        const add = findChild(page, "addBuzzer");
        verify(!!add, "Object exists");
        mouseClick(add);
        tryCompare(stubAdmin.box.esphome, "lastKind", 0);
        mouseClick(findChild(page, "addLight"));
        tryCompare(stubAdmin.box.esphome, "lastKind", 1);
        compare(stubAdmin.box.esphome.count, 5);
    }

    function test_a_second_light_ring_is_not_offered() {
        stubAdmin.box.esphome.hasLight = true;
        const page = createTemporaryObject(pageComponent, testCase);
        compare(findChild(page, "addLight").enabled, false);
        compare(findChild(page, "addBuzzer").enabled, true);
    }

    function test_a_saved_id_cannot_be_typed_over() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 0, "deviceId").readOnly, true);
        compare(rowChild(page, 2, "deviceId").readOnly, false);
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(page.section, stubAdmin.box.buzzerSection);
        compare(page.deviceKinds, [3, 4]);
        compare(page.claims, ["esphome"]);
    }

    function test_removing_a_buzzer_a_session_uses_asks_first() {
        stubAdmin.sessions.users = ["Foto"];
        const page = createTemporaryObject(pageComponent, testCase);
        mouseClick(rowChild(page, 0, "removeDevice"));
        const dialog = findChild(page, "removeBuzzerDialog");
        tryVerify(() => dialog.opened);
        compare(findChild(dialog, "removeBuzzerText").text, "Session „Foto“ nutzt diesen Buzzer. Sie zeigt ihn danach als fehlend, bis er auf ihrer Seite ersetzt oder entfernt wird.");
        // It lies outside the menu, so it brings the menu's font itself.
        compare(dialog.font.pixelSize, 20);
        compare(stubAdmin.box.esphome.count, 3);
        mouseClick(findChild(dialog, "removeBuzzerConfirm"));
        tryCompare(stubAdmin.box.esphome, "count", 2);
        compare(stubAdmin.box.esphome.get(0).deviceId, "licht");
    }

    function test_cancelling_keeps_the_buzzer() {
        stubAdmin.sessions.users = ["Foto"];
        const page = createTemporaryObject(pageComponent, testCase);
        mouseClick(rowChild(page, 0, "removeDevice"));
        const dialog = findChild(page, "removeBuzzerDialog");
        tryVerify(() => dialog.opened);
        mouseClick(findChild(dialog, "removeBuzzerCancel"));
        tryVerify(() => !dialog.opened);
        compare(stubAdmin.box.esphome.count, 3);
    }

    function test_two_sessions_are_named() {
        stubAdmin.sessions.users = ["Foto", "GIF"];
        const page = createTemporaryObject(pageComponent, testCase);
        mouseClick(rowChild(page, 0, "removeDevice"));
        const dialog = findChild(page, "removeBuzzerDialog");
        tryVerify(() => dialog.opened);
        compare(findChild(dialog, "removeBuzzerText").text, "Die Sessions „Foto“, „GIF“ nutzen diesen Buzzer. Sie zeigen ihn danach als fehlend, bis er auf ihren Seiten ersetzt oder entfernt wird.");
    }

    function test_removing_an_unused_buzzer_asks_nothing() {
        const page = createTemporaryObject(pageComponent, testCase);
        mouseClick(rowChild(page, 0, "removeDevice"));
        tryCompare(stubAdmin.box.esphome, "count", 2);
        compare(findChild(page, "removeBuzzerDialog").opened, false);
    }

    function test_remove_drops_a_device() {
        const page = createTemporaryObject(pageComponent, testCase);
        mouseClick(rowChild(page, 0, "removeDevice"));
        tryCompare(stubAdmin.box.esphome, "count", 2);
        compare(stubAdmin.box.esphome.get(0).deviceId, "licht");
    }

    function test_a_refused_address_goes_back_and_follows_the_model_again() {
        const page = createTemporaryObject(pageComponent, testCase);
        const field = rowChild(page, 0, "deviceUrl");
        // As if the field had been emptied, which the model refuses.
        field.text = "";
        field.editingFinished();
        compare(field.text, "http://a.local");
        stubAdmin.box.esphome.setProperty(0, "url", "http://neu.local");
        tryCompare(field, "text", "http://neu.local");
    }

    function test_typing_writes_to_the_model() {
        const page = createTemporaryObject(pageComponent, testCase);
        const url = rowChild(page, 0, "deviceUrl");
        url.forceActiveFocus();
        keyClick(Qt.Key_End);
        keyClick(Qt.Key_X);
        tryCompare(stubAdmin.box.esphome.get(0), "url", "http://a.localx");
        const id = rowChild(page, 2, "deviceId");
        id.forceActiveFocus();
        keyClick(Qt.Key_End);
        keyClick(Qt.Key_X);
        tryCompare(stubAdmin.box.esphome.get(2), "deviceId", "buzzer-2x");
    }

    // The address takes the free room and gives way first, so the button after it stays on the page.
    // The page keeps its margin of 16 px at the right.
    function test_a_row_fills_the_page_and_stays_on_it_data() {
        return [{ tag: "wide", width: 900 }, { tag: "small touch screen", width: 640 }];
    }

    function test_a_row_fills_the_page_and_stays_on_it(data) {
        const page = createTemporaryObject(pageComponent, testCase, { width: data.width });
        const remove = rowChild(page, 0, "removeDevice");
        waitForItemPolished(page);
        tryVerify(() => Math.abs(remove.mapToItem(page, remove.width, 0).x - (page.width - 16)) < 1);
    }

    function test_each_row_shows_its_own_problems() {
        stubAdmin.fieldProblems = { "esphome[1].url": "must start with http://", "esphome[2].id": "'x' is used twice" };
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 0, "urlProblem").text, "");
        compare(rowChild(page, 1, "urlProblem").text, "must start with http://");
        compare(rowChild(page, 2, "idProblem").text, "'x' is used twice");
    }
}
