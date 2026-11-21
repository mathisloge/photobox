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
    name: "FilePickButton"
    when: windowShown
    visible: true
    width: 900
    height: 700

    // Stands in for the admin view model and records what it was asked to copy.
    QtObject {
        id: stubAdmin
        property url stickFolder: "file:///media"
        property url importedFile
        property int importedPlace: -1
        property bool importing: false
        signal imported(string relative_path, int place)
        signal importFailed(string message)
        function importFile(file, place) {
            importedFile = file;
            importedPlace = place;
        }
    }

    Component {
        id: buttonComponent
        FilePickButton {
            admin: stubAdmin
            place: 1
            nameFilters: [qsTr("QML-Dateien (*.qml)")]
        }
    }

    function init() {
        stubAdmin.importedFile = "";
        stubAdmin.importedPlace = -1;
    }

    function test_a_click_opens_the_dialog() {
        const button = createTemporaryObject(buttonComponent, testCase);
        verify(!!button, "Component exists");
        const dialog = findChild(button, "fileDialog");
        verify(!!dialog, "Object exists");
        mouseClick(button);
        tryCompare(dialog, "visible", true);
        dialog.reject();
        tryCompare(dialog, "visible", false);
        compare(stubAdmin.importedPlace, -1);
    }

    function test_the_chosen_file_goes_to_the_admin_with_its_place() {
        const button = createTemporaryObject(buttonComponent, testCase);
        const dialog = findChild(button, "fileDialog");
        const chosen = Qt.resolvedUrl("tst_FilePickButton.qml");
        // As if the admin went to the file's folder.
        dialog.currentFolder = Qt.resolvedUrl(".");
        mouseClick(button);
        tryCompare(dialog, "visible", true);
        dialog.selectedFile = chosen;
        // accept() would take the choice from the dialog's own list, where a test selects nothing. The dialog
        // says accepted() once a file was tapped, so the test says it the same way.
        dialog.accepted();
        tryCompare(stubAdmin, "importedPlace", 1);
        compare(stubAdmin.importedFile, chosen);
    }

    // The dialog lies on the window's overlay, so it must not stay when the menu closes under it.
    function test_the_dialog_goes_when_the_button_does() {
        const button = createTemporaryObject(buttonComponent, testCase);
        const dialog = findChild(button, "fileDialog");
        mouseClick(button);
        tryCompare(dialog, "visible", true);
        button.visible = false;
        tryCompare(dialog, "visible", false);
        compare(stubAdmin.importedPlace, -1);
    }

    SignalSpy {
        id: copiedSpy
        signalName: "copied"
    }

    SignalSpy {
        id: failedSpy
        signalName: "copyFailed"
    }

    // The admin copies for every page, so a button only hears about the file it asked for.
    function test_only_the_button_that_asked_hears_how_the_copy_went() {
        const button = createTemporaryObject(buttonComponent, testCase);
        copiedSpy.target = button;
        copiedSpy.clear();
        failedSpy.target = button;
        failedSpy.clear();
        stubAdmin.imported("other/file.pem", 1);
        compare(copiedSpy.count, 0);
        const dialog = findChild(button, "fileDialog");
        dialog.selectedFile = Qt.resolvedUrl("tst_FilePickButton.qml");
        dialog.accepted();
        compare(button.copying, true);
        stubAdmin.imported("certificates/nas.pem", 1);
        tryCompare(copiedSpy, "count", 1);
        compare(copiedSpy.signalArguments[0][0], "certificates/nas.pem");
        compare(button.copying, false);
        dialog.accepted();
        stubAdmin.importFailed("kaputt");
        tryCompare(failedSpy, "count", 1);
        compare(failedSpy.signalArguments[0][0], "kaputt");
        compare(button.copying, false);
    }
}
