// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Photobox.Bridge
import Photobox.Guest

TestCase {
    id: testCase
    name: "GuestFlow"
    when: windowShown
    visible: true
    width: 800
    height: 450

    ListModel {
        id: noSessions
    }

    // Stands in for the guest view model. GuestViewModel.test.cpp pins these names against the real one.
    QtObject {
        id: stubGuest
        property int screen: GuestViewModel.Idle
        property bool cameraReady: true
        property bool paused: false
        property var sessions: noSessions
        property var recentShots: []
        property var stackedShots: []
        property string eventName: "Anna & Ben"
        property bool anyBuzzer: false
        property bool sessionBuzzer: false
        property var slotBoxes: []
        property real collageAspect: 0
        property string previewSource: ""
        property int countdown: 0
        property int shot: 0
        property int shots: 0
        property bool printOffered: false
        property int copies: 1
        property int maxCopies: 1
        property bool printSent: false
        property int printConfirmMs: 0
        property bool phoneOffered: false
        property string wifiQrSource: ""
        property string downloadQrSource: ""
        property string downloadUrl: ""
        property int nextRoundMs: 0
        property int nextRoundRevision: 0
        property bool spaceWarning: false
        property real freeGigabytes: -1
        property bool savesFailing: false

        function press() {
        }
    }

    QtObject {
        id: stubTheme
        property color paper: "#f2e9dc"
        property color ink: "#4a3328"
        property color accent: "#c2185b"
        property string titleFamily: ""
    }

    ListModel {
        id: twoSessions
        ListElement { sessionId: "a"; name: "Einzelfoto"; color: "#c2185b" }
        ListElement { sessionId: "b"; name: "Collage"; color: "#1565c0" }
    }

    Component {
        id: screensComponent
        GuestScreens {
            anchors.fill: parent
            guest: stubGuest
            theme: stubTheme
        }
    }

    function init() {
        stubGuest.previewSource = "";
        stubGuest.stackedShots = [];
        stubGuest.screen = GuestViewModel.Idle;
        stubGuest.cameraReady = true;
        stubGuest.countdown = 0;
        stubGuest.spaceWarning = false;
        stubGuest.freeGigabytes = -1;
        stubGuest.savesFailing = false;
        stubGuest.printOffered = false;
        stubGuest.phoneOffered = false;
        stubGuest.nextRoundMs = 0;
        stubGuest.sessions = noSessions;
    }

    function overlaps(screens, a, b) {
        const ra = a.mapToItem(screens, 0, 0);
        const rb = b.mapToItem(screens, 0, 0);
        return ra.x < rb.x + b.width && rb.x < ra.x + a.width && ra.y < rb.y + b.height && rb.y < ra.y + a.height;
    }

    function test_the_warning_is_big_and_clear_of_the_idle_buttons() {
        stubGuest.sessions = twoSessions;
        const screens = createTemporaryObject(screensComponent, testCase);
        stubGuest.spaceWarning = true;
        stubGuest.freeGigabytes = 1.4;
        const warning = findChild(screens, "spaceWarning");
        verify(warning.font.pixelSize >= 0.04 * screens.height);
        verify(warning.width > screens.width * 0.9);
        const row = findChild(screens, "sessionRow");
        verify(row.visible);
        verify(!overlaps(screens, warning, row));
        for (let i = 0; i < row.children.length; ++i)
            if (row.children[i].objectName === "sessionButton")
                verify(!overlaps(screens, warning, row.children[i]));
    }

    function test_the_warning_is_clear_of_the_presentation_blocks() {
        const screens = createTemporaryObject(screensComponent, testCase);
        stubGuest.printOffered = true;
        stubGuest.phoneOffered = true;
        stubGuest.nextRoundMs = 20000;
        stubGuest.screen = GuestViewModel.Presentation;
        stubGuest.spaceWarning = true;
        stubGuest.freeGigabytes = 1.4;
        const warning = findChild(screens, "spaceWarning");
        for (const name of ["printBlock", "phoneBlock", "nextRoundNote"]) {
            const item = findChild(screens, name);
            verify(item.visible, name);
            verify(!overlaps(screens, warning, item), name);
        }
    }

    function test_a_low_disk_is_announced_with_its_free_space() {
        const screens = createTemporaryObject(screensComponent, testCase);
        const warning = findChild(screens, "spaceWarning");
        compare(warning.visible, false);
        stubGuest.spaceWarning = true;
        stubGuest.freeGigabytes = 1.4;
        verify(warning.visible);
        verify(warning.text.indexOf("1,4 GB") >= 0);
        verify(warning.text.indexOf("Personal") >= 0);
        stubGuest.spaceWarning = false;
        compare(warning.visible, false);
    }

    function test_failing_saves_are_announced_even_without_a_known_space() {
        const screens = createTemporaryObject(screensComponent, testCase);
        const warning = findChild(screens, "spaceWarning");
        stubGuest.spaceWarning = true;
        stubGuest.savesFailing = true;
        verify(warning.visible);
        compare(warning.text, "Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid.");
    }

    function test_the_warning_shows_on_every_screen_data() {
        return [
            { tag: "idle", screen: GuestViewModel.Idle },
            { tag: "countdown", screen: GuestViewModel.Countdown },
            { tag: "presentation", screen: GuestViewModel.Presentation },
            { tag: "waiting for the camera", screen: GuestViewModel.WaitingForCamera }
        ];
    }

    function test_the_warning_shows_on_every_screen(data) {
        const screens = createTemporaryObject(screensComponent, testCase);
        stubGuest.spaceWarning = true;
        stubGuest.freeGigabytes = 1.4;
        stubGuest.screen = data.screen;
        const warning = findChild(screens, "spaceWarning");
        verify(warning.visible);
        verify(warning.x >= 0 && warning.x + warning.width <= screens.width);
        verify(warning.y >= 0 && warning.y + warning.height <= screens.height);
    }

    function test_a_session_grows_the_photo_to_full_screen() {
        const screens = createTemporaryObject(screensComponent, testCase);
        const stage = findChild(screens, "liveStage");
        verify(!stage.fullScreen);
        stubGuest.screen = GuestViewModel.Countdown;
        stubGuest.countdown = 3;
        verify(stage.fullScreen);
        tryCompare(stage, "covering", true);
        compare(stage.width, testCase.width);
        verify(findChild(screens, "countdownOverlay").visible);
        verify(findChild(screens, "shotStack").visible);
    }

    function test_the_photo_stays_full_screen_between_shots_data() {
        return [
            { tag: "capturing", screen: GuestViewModel.Capturing },
            { tag: "waiting", screen: GuestViewModel.WaitingForPress }
        ];
    }

    function test_the_photo_stays_full_screen_between_shots(data) {
        const screens = createTemporaryObject(screensComponent, testCase);
        const stage = findChild(screens, "liveStage");
        stubGuest.screen = data.screen;
        tryCompare(stage, "covering", true);
        verify(stage.visible);
        verify(findChild(screens, "shotStack").visible);
    }

    function test_a_shot_shown_big_lies_on_paper_instead_of_the_live_view() {
        const screens = createTemporaryObject(screensComponent, testCase);
        const stage = findChild(screens, "liveStage");
        stubGuest.screen = GuestViewModel.Countdown;
        tryCompare(stage, "covering", true);
        stubGuest.screen = GuestViewModel.ShotPreview;
        verify(findChild(screens, "previewPaper").visible);
        compare(stage.visible, false);
        // It stays grown, so the next countdown has the live view at once.
        verify(stage.fullScreen);
        stubGuest.screen = GuestViewModel.Countdown;
        compare(findChild(screens, "previewPaper").visible, false);
        verify(stage.visible);
        compare(stage.width, testCase.width);
    }

    function test_a_session_that_ends_during_the_move_shows_idle() {
        const screens = createTemporaryObject(screensComponent, testCase);
        const stage = findChild(screens, "liveStage");
        stubGuest.screen = GuestViewModel.Countdown;
        stubGuest.countdown = 3;
        wait(100);
        stubGuest.screen = GuestViewModel.Idle;
        compare(stage.fullScreen, false);
        compare(findChild(screens, "countdownOverlay").visible, false);
        compare(findChild(screens, "shotStack").visible, false);
        tryCompare(stage, "rotation", -2.5);
        verify(stage.width < testCase.width);
    }

    function test_a_camera_that_goes_away_shows_the_waiting_overlay_over_everything() {
        const screens = createTemporaryObject(screensComponent, testCase);
        stubGuest.screen = GuestViewModel.Countdown;
        stubGuest.countdown = 3;
        stubGuest.screen = GuestViewModel.WaitingForCamera;
        const overlay = findChild(screens, "waitingOverlay");
        verify(overlay.visible);
        compare(screens.children[screens.children.length - 1], overlay);
        compare(findChild(screens, "countdownOverlay").visible, false);
        compare(findChild(screens, "shotStack").visible, false);
    }

    function test_a_box_without_a_camera_says_so_on_the_idle_screen() {
        const screens = createTemporaryObject(screensComponent, testCase);
        stubGuest.cameraReady = false;
        verify(findChild(screens, "waitingOverlay").visible);
        compare(findChild(screens, "sessionRow").visible, false);
    }

    function test_a_photo_in_the_air_is_gone_from_the_next_screen_data() {
        return [
            { tag: "the session ended", screen: GuestViewModel.Idle },
            { tag: "the camera went away", screen: GuestViewModel.WaitingForCamera }
        ];
    }

    function test_a_photo_in_the_air_is_gone_from_the_next_screen(data) {
        const pixel = "image://qr/c2hvdCAx";
        const screens = createTemporaryObject(screensComponent, testCase);
        stubGuest.stackedShots = [pixel];
        stubGuest.previewSource = pixel;
        stubGuest.screen = GuestViewModel.ShotPreview;
        const big = findChild(screens, "bigPhoto");
        tryCompare(big, "visible", true);
        stubGuest.previewSource = "";
        stubGuest.screen = data.screen;
        compare(big.visible, false);
        compare(findChild(screens, "shotStack").visible, false);
    }

    function test_the_collage_assembles_on_paper_and_gives_way_to_the_result() {
        const screens = createTemporaryObject(screensComponent, testCase);
        const assembly = findChild(screens, "collageAssembly");
        compare(assembly.visible, false);
        stubGuest.screen = GuestViewModel.Processing;
        verify(assembly.visible);
        compare(findChild(screens, "liveStage").visible, false);
        compare(findChild(screens, "shotStack").visible, false);
        stubGuest.screen = GuestViewModel.Presentation;
        compare(assembly.visible, false);
    }

    function test_a_session_that_fails_during_the_assembly_shows_idle() {
        const screens = createTemporaryObject(screensComponent, testCase);
        const stage = findChild(screens, "liveStage");
        stubGuest.screen = GuestViewModel.Processing;
        stubGuest.screen = GuestViewModel.Idle;
        compare(findChild(screens, "collageAssembly").visible, false);
        verify(stage.visible);
        tryCompare(stage, "rotation", -2.5);
    }

    function test_an_open_admin_menu_hides_the_live_view() {
        const screens = createTemporaryObject(screensComponent, testCase, { covered: true });
        compare(findChild(screens, "liveStage").visible, false);
    }
}
