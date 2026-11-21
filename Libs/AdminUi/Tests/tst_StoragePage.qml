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
    name: "StoragePage"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model, with the roles and calls of the target model and the backlog by name.
    QtObject {
        id: stubAdmin
        // What every page reads.
        property bool busy: false
        property var problems: []
        property var fieldProblems: ({})
        property url stickFolder: "file:///media"
        property int refreshed: 0
        property bool importing: false
        signal imported(string relative_path, int place)
        signal importFailed(string message)
        function refreshStatus() {
            refreshed += 1;
        }
        function importFile(file, place) {}
        property QtObject status: QtObject {
            property var targetWaiting: ({ "cloud": 3 })
            property var errorKinds: []
        }
        property QtObject box: QtObject {
            property QtObject storageSection: QtObject {
                property string label: "Speicher"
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
            property ListModel storage: ListModel {
                property int resent: -1
                function add() {
                    append({ targetId: "neu", url: "https://", user: "", password: "", caFile: "", saved: false });
                }
                function resend(row) {
                    resent = row;
                }
            }
        }
    }

    Component {
        id: pageComponent
        StoragePage {
            width: 900
            height: 700
            admin: stubAdmin
        }
    }

    function init() {
        stubAdmin.fieldProblems = {};
        stubAdmin.refreshed = 0;
        stubAdmin.status.targetWaiting = { "cloud": 3 };
        stubAdmin.importing = false;
        const targets = stubAdmin.box.storage;
        targets.resent = -1;
        targets.clear();
        targets.append({ targetId: "cloud", url: "https://a/dav", user: "anna", password: "geheim", caFile: "", saved: true });
        targets.append({ targetId: "neu", url: "https://b/dav", user: "", password: "", caFile: "", saved: false });
    }

    function rowChild(page, row, name) {
        const list = findChild(page, "targetList");
        tryVerify(() => list.itemAt(row) !== null);
        const child = findChild(list.itemAt(row), name);
        verify(!!child, "Object exists");
        return child;
    }

    function test_the_page_brings_its_section() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(page.section, stubAdmin.box.storageSection);
        compare(page.deviceKinds, [2, 6]);
        compare(page.claims, ["storage"]);
    }

    function test_the_password_field_hides_what_it_holds() {
        const page = createTemporaryObject(pageComponent, testCase);
        verify(!!page, "Component exists");
        const field = rowChild(page, 0, "targetPassword");
        compare(field.echoMode, TextInput.Password);
        compare(field.text, "geheim");
        verify(field.displayText !== "geheim");
    }

    function test_resend_is_off_until_a_target_is_saved() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 1, "resend").enabled, false);
        const saved = rowChild(page, 0, "resend");
        compare(saved.enabled, true);
        mouseClick(saved);
        tryCompare(stubAdmin.box.storage, "resent", 0);
    }

    function test_a_row_says_how_many_photos_wait() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 0, "waiting").text, "3 Fotos warten");
        compare(rowChild(page, 1, "waiting").visible, false);
    }

    function test_a_saved_target_that_does_not_run_says_so_and_sends_nothing() {
        stubAdmin.status.targetWaiting = {};
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 0, "waiting").text, "Dieses Ziel arbeitet nicht, der Status sagt warum");
        compare(rowChild(page, 0, "resend").enabled, false);
    }

    function test_the_waiting_photos_are_read_while_the_page_shows() {
        const page = createTemporaryObject(pageComponent, testCase);
        tryVerify(() => stubAdmin.refreshed > 0);
        const timer = findChild(page, "waitingTimer");
        verify(!!timer, "Object exists");
        compare(timer.running, true);
        page.visible = false;
        compare(timer.running, false);
    }

    function test_the_question_goes_when_the_page_does() {
        const page = createTemporaryObject(pageComponent, testCase);
        const dialog = findChild(page, "confirmRemove");
        mouseClick(rowChild(page, 0, "removeTarget"));
        tryCompare(dialog, "visible", true);
        page.visible = false;
        tryCompare(dialog, "visible", false);
        compare(stubAdmin.box.storage.count, 2);
    }

    // A row far down the page must still be there when the copy it asked for comes back.
    function test_a_row_lives_on_while_it_is_scrolled_away() {
        const targets = stubAdmin.box.storage;
        for (let i = 0; i < 8; ++i)
            targets.append({ targetId: "ziel-" + i, url: "https://x/dav", user: "", password: "", caFile: "", saved: false });
        const page = createTemporaryObject(pageComponent, testCase, { height: 200 });
        const button = rowChild(page, 9, "pickCertificate");
        button.copying = true;
        stubAdmin.imported("certificates/far.pem", 1);
        tryCompare(targets.get(9), "caFile", "certificates/far.pem");
    }

    function test_every_pick_button_is_off_while_a_copy_runs() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 0, "pickCertificate").enabled, true);
        stubAdmin.importing = true;
        compare(rowChild(page, 0, "pickCertificate").enabled, false);
        compare(rowChild(page, 1, "pickCertificate").enabled, false);
    }

    function test_a_saved_id_cannot_be_typed_over() {
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 0, "targetId").readOnly, true);
        compare(rowChild(page, 1, "targetId").readOnly, false);
    }

    function test_removing_a_saved_target_asks_once() {
        const page = createTemporaryObject(pageComponent, testCase);
        const dialog = findChild(page, "confirmRemove");
        verify(!!dialog, "Object exists");
        mouseClick(rowChild(page, 0, "removeTarget"));
        tryCompare(dialog, "visible", true);
        compare(stubAdmin.box.storage.count, 2);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(stubAdmin.box.storage.count, 2);
        mouseClick(rowChild(page, 0, "removeTarget"));
        tryCompare(dialog, "visible", true);
        dialog.accept();
        tryCompare(stubAdmin.box.storage, "count", 1);
        compare(stubAdmin.box.storage.get(0).targetId, "neu");
    }

    function test_removing_a_new_target_asks_nothing() {
        const page = createTemporaryObject(pageComponent, testCase);
        const dialog = findChild(page, "confirmRemove");
        mouseClick(rowChild(page, 1, "removeTarget"));
        tryCompare(stubAdmin.box.storage, "count", 1);
        compare(dialog.visible, false);
    }

    function test_typing_writes_to_the_model() {
        const page = createTemporaryObject(pageComponent, testCase);
        const url = rowChild(page, 0, "targetUrl");
        url.forceActiveFocus();
        keyClick(Qt.Key_End);
        keyClick(Qt.Key_X);
        tryCompare(stubAdmin.box.storage.get(0), "url", "https://a/davx");
        const password = rowChild(page, 0, "targetPassword");
        password.forceActiveFocus();
        keyClick(Qt.Key_End);
        keyClick(Qt.Key_X);
        tryCompare(stubAdmin.box.storage.get(0), "password", "geheimx");
    }

    function test_each_field_shows_its_own_problem() {
        stubAdmin.fieldProblems = {
            "storage[1].id": "id wrong",
            "storage[1].webdav.url": "url wrong",
            "storage[1].webdav.user": "user wrong",
            "storage[1].webdav.password": "password wrong",
            "storage[1].webdav.ca_file": "file wrong"
        };
        const page = createTemporaryObject(pageComponent, testCase);
        compare(rowChild(page, 0, "urlProblem").text, "");
        compare(rowChild(page, 1, "idProblem").text, "id wrong");
        compare(rowChild(page, 1, "urlProblem").text, "url wrong");
        compare(rowChild(page, 1, "userProblem").text, "user wrong");
        compare(rowChild(page, 1, "passwordProblem").text, "password wrong");
        compare(rowChild(page, 1, "certificateProblem").text, "file wrong");
    }

    function test_a_copied_certificate_lands_in_the_row_that_picked_it() {
        const page = createTemporaryObject(pageComponent, testCase);
        rowChild(page, 1, "pickCertificate").copying = true;
        stubAdmin.imported("certificates/nas.pem", 1);
        tryCompare(stubAdmin.box.storage.get(1), "caFile", "certificates/nas.pem");
        compare(stubAdmin.box.storage.get(0).caFile, "");
        const clear = rowChild(page, 1, "clearCertificate");
        tryCompare(clear, "visible", true);
        mouseClick(clear);
        tryCompare(stubAdmin.box.storage.get(1), "caFile", "");
    }

    function test_a_failed_copy_shows_in_the_row_that_picked_it() {
        const page = createTemporaryObject(pageComponent, testCase);
        rowChild(page, 0, "pickCertificate").copying = true;
        stubAdmin.importFailed("Die Datei konnte nicht kopiert werden");
        tryCompare(rowChild(page, 0, "copyProblem"), "text", "Die Datei konnte nicht kopiert werden");
        compare(rowChild(page, 1, "copyProblem").text, "");
    }

    // The address gives way first, so the button after it stays on the page.
    function test_a_row_stays_on_the_page_data() {
        return [{ tag: "wide", width: 900 }, { tag: "small touch screen", width: 640 }];
    }

    function test_a_row_stays_on_the_page(data) {
        const page = createTemporaryObject(pageComponent, testCase, { width: data.width });
        const remove = rowChild(page, 0, "removeTarget");
        waitForItemPolished(page);
        // The scroll bar keeps its room at the right edge.
        tryVerify(() => {
            const right = remove.mapToItem(page, remove.width, 0).x;
            return right <= page.width && page.width - right < 24;
        });
    }
}
