// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Stands in for the admin view model in the menu's tests. It counts the touches, the applies and the status reads.
QtObject {
    id: stub

    property bool unlocked: true
    property int lockedSeconds: 0
    property bool pinSet: true
    property bool boxBroken: false
    property bool eventBroken: false
    property bool repairNeeded: false
    property bool replaceBroken: false
    property var appliedWith: undefined
    property bool busy: false
    property bool waitingForGuests: false
    property var problems: []
    property var fieldProblems: ({})
    property url stickFolder: "file:///media"
    property bool importing: false
    property string eventName: "Hochzeit"
    property QtObject collage: QtObject {
        property bool previewing: false
        property string session: ""
        property string preview: ""
        property string problem: ""
        function useTemplate(row, path) {}
        function readTemplateSlots(row) {}
        function previewSession(row) {}
    }
    property QtObject camera: QtObject {
        property var settings: []
        property string problem: ""
        property bool keepingFails: false
        function refresh() {}
        function apply(id, value) {}
        function focusNow() {}
    }
    signal imported(string relative_path, int place)
    signal importFailed(string message)
    function importFile(file, place) {}
    property QtObject box: QtObject {
        property bool keepPhotosOnCamera: false
        property bool wifiEnabled: false
        property string wifiSsid: ""
        property string wifiPassword: ""
        property bool downloadEnabled: false
        property string downloadAddress: ""
        property int downloadPort: 8080
        property var addresses: []
        property bool printerEnabled: false
        property string printerDestination: ""
        property var printerQueues: []
        property var paperSizes: []
        property string paperSize: ""
        property string printerProblem: ""
        property var buzzerIds: []
        property ListModel esphome: ListModel {}
        property ListModel storage: ListModel {}
        function refreshAddresses() {}
        function refreshPrinters() {}
        function choosePaper(media) {}
        function useAddress(ipv4) {}
    }
    property QtObject event: QtObject {
        property string name: "Hochzeit"
        property string date: "2026-11-14"
        property int countdown: 3
        property int previewDuration: 6
        property int printConfirmDelay: 5
        property int downloadDuration: 45
        property int shotPreviewDuration: 2
        property int nextShotTimeout: 60
        property int captureTimeout: 15
        property color paperColor: "#f2e9dc"
        property color inkColor: "#2b1d17"
        property color accentColor: "#c2185b"
        property string titleFont: ""
    }
    property var events: []
    property string currentEvent: ""
    property ListModel sessions: ListModel {}
    property ListModel status: ListModel {
        property var peripheralHealth: ({})
        property var targetWaiting: ({})
        property var errorKinds: []
    }
    property var logLines: []
    property int touches: 0
    property int applies: 0
    property int statusReads: 0
    property string newPin: ""

    function touch() {
        touches += 1;
    }
    function apply(replace) {
        applies += 1;
        appliedWith = replace;
    }
    function lock() {
        unlocked = false;
        replaceBroken = false;
    }
    function unlock(pin) {
        unlocked = !pinSet || pin === "2468";
        return unlocked;
    }
    function problemFor(field) {
        return "";
    }
    function discard() {}
    function refreshLog() {}
    function refreshStatus() {
        statusReads += 1;
    }
    function setPin(pin, replace) {
        newPin = pin;
    }
    function switchEvent(id, replace) {}
    function createEvent(name, date, replace) {}
}
