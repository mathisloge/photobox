// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Stands in for the admin view model in the menu's tests. It counts the touches, the Ablauf saves and the status reads,
// and keeps the answers to the leave dialog.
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
        property QtObject section: QtObject {
            property string label: "Kamera"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: false
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {}
        }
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
        // The test says whether it holds an edit.
        property QtObject printerSection: QtObject {
            property string label: "Drucker"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
        property QtObject storageSection: QtObject {
            property string label: "Speicher"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
        property QtObject buzzerSection: QtObject {
            property string label: "Buzzer & Licht"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
        property QtObject networkSection: QtObject {
            property string label: "WLAN & Download"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
        property QtObject boxSection: QtObject {
            property string label: "Box"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: false
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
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
        property QtObject detailsSection: QtObject {
            property string label: "Event"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
        property QtObject timingSection: QtObject {
            property string label: "Ablauf"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            // The real host saves with the tick the menu holds.
            function apply() {
                stub.applies += 1;
                stub.appliedWith = stub.replaceBroken;
            }
            function discard() {
                changed = false;
            }
        }
        property QtObject lookSection: QtObject {
            property string label: "Aussehen"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
    }
    property var events: []
    property string currentEvent: ""
    property string newEventProblem: ""
    property string newEventNameProblem: ""
    property string switchedTo: ""
    property ListModel sessions: ListModel {
        property QtObject listSection: QtObject {
            property string label: "Sessions"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
        property QtObject sessionSection: QtObject {
            property string sessionId: ""
            property string label: "Session"
            property bool changed: false
            property bool busy: stub.busy
            property bool saving: false
            property bool waitsForGuests: true
            property var changedFields: []
            property var problems: []
            property var fieldProblems: ({})
            function apply() {}
            function discard() {
                changed = false;
            }
        }
        function sessionsUsing(buzzerId) {
            return [];
        }
    }
    property ListModel status: ListModel {
        property var peripheralHealth: ({})
        property var targetWaiting: ({})
        property var errorKinds: []
    }
    property var logLines: []
    property var guestWarnings: []
    property int logReads: 0
    property int touches: 0
    property int applies: 0
    property int statusReads: 0
    property string newPin: ""
    property var openSection: null
    property var leaveAnswers: []

    signal leaveAllowed

    function requestLeave() {
        return !openSection || !openSection.changed;
    }
    // A discard lets the menu go at once. A save lets it go once the test says the save is done.
    function answerLeave(answer) {
        leaveAnswers = leaveAnswers.concat([answer]);
        if (answer === 1) {
            openSection.discard();
            leaveAllowed();
        }
    }

    function touch() {
        touches += 1;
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
    function refreshLog() {
        logReads += 1;
    }
    function refreshStatus() {
        statusReads += 1;
    }
    function setPin(pin) {
        newPin = pin;
    }
    // A broken box.json refuses the switch until the tick allows replacing it, as the store does.
    function switchEvent(id) {
        switchedTo = id;
        if (boxBroken && !replaceBroken) {
            problems = [{ file: "box.json", line: 0, field: "", message: "is kept until it is replaced on purpose" }];
            return;
        }
        problems = [];
        currentEvent = id;
    }
    function createEvent(name, date) {}
}
