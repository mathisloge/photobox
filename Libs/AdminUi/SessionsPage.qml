// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The sessions guests can start, as cards in their order. A card opens the session's own page.
// A removal or a move is saved at once. A session's page saves that session, and a new one with it.
AdminPage {
    id: page

    // The id of the session whose page shows, or empty while the list shows.
    property string openedSession: ""
    // The page of the opened session, once it is built.
    property var shownPage: null
    readonly property var sessions: page.admin.sessions
    // Another event brings other sessions, even when one has the same id.
    readonly property string runningEvent: page.admin.currentEvent ?? ""
    property string shownEvent: ""

    // Leaves the list for a session's page, once the list lets the admin go.
    function openSession(id) {
        page.menu.guard(() => {
            if (page.hasSession(id))
                page.showSession(id);
        });
    }

    // A new session starts on its own page with the defaults. That page's save adds it to the event.
    // The list saves its changes at once, so the guard asks only when a save of the list was refused.
    function addSession() {
        page.menu.guard(() => page.showSession(page.sessions.add()));
    }

    function showSession(id) {
        page.sessions.sessionSection.sessionId = id;
        page.openedSession = id;
    }

    // Goes back to the list, once the session's page lets the admin go.
    function closeSession() {
        page.menu.guard(() => page.showList());
    }

    function showList() {
        page.openedSession = "";
        page.sessions.sessionSection.sessionId = "";
    }

    function hasSession(id) {
        for (let i = 0; i < sessionPages.count; ++i) {
            if (sessionPages.itemAt(i)?.sessionId === id)
                return true;
        }
        return false;
    }

    // A discard or a reload may take the shown session away, and nothing is left to ask about then.
    function closeIfGone() {
        if (page.openedSession !== "" && !page.hasSession(page.openedSession))
            page.showList();
    }

    function rowHasProblem(row) {
        const claims = ["sessions[" + row + "]"];
        return page.claimedProblems.some(problem => page.covers(claims, problem.field)) || page.ownSaveProblems.some(problem => page.covers(claims, problem.field));
    }

    title: qsTr("Sessions")
    group: qsTr("Vorbereitung")
    claims: ["sessions"]
    shownClaims: page.shownPage ? page.shownPage.claims : page.claims
    scrolls: false
    section: page.openedSession === "" ? page.sessions.listSection : page.sessions.sessionSection
    savesAtOnce: page.openedSession === ""

    Component.onCompleted: page.shownEvent = page.runningEvent
    // The question lies on the window's overlay, so it would stay open over the guests once the menu closes.
    onVisibleChanged: {
        if (!visible)
            removeDialog.close();
    }
    onRunningEventChanged: {
        if (page.runningEvent === page.shownEvent)
            return;
        page.shownEvent = page.runningEvent;
        page.showList();
    }
    // The next person starts on the list, not on the page the last one left open.
    Connections {
        target: page.admin
        function onUnlockedChanged() {
            if (!page.admin.unlocked)
                page.showList();
        }
    }

    ListView {
        id: list
        objectName: "sessionList"
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: page.openedSession === ""
        clip: true
        spacing: 12
        // The style draws a scroll bar even when every card fits.
        ScrollBar.vertical: ScrollBar {
            visible: list.contentHeight > list.height
        }
        model: page.sessions

        delegate: SessionCard {
            id: card

            objectName: "sessionCard"
            width: ListView.view.width
            buzzerIds: page.admin.box.buzzerIds
            hasProblem: page.rowHasProblem(card.index)
            isLast: card.index === list.count - 1
            removable: list.count > 1
            onOpenAsked: page.openSession(card.sessionId)
            onMoveUpAsked: page.sessions.move(card.index, card.index - 1)
            onMoveDownAsked: page.sessions.move(card.index, card.index + 1)
            onRemoveAsked: {
                removeDialog.row = card.index;
                removeDialog.sessionName = card.name;
                removeDialog.open();
            }
        }
    }

    Button {
        objectName: "addSession"
        visible: page.openedSession === ""
        text: qsTr("Session hinzufügen")
        onClicked: page.addSession()
    }

    RemoveSessionDialog {
        id: removeDialog
        objectName: "removeSessionDialog"
        onConfirmed: row => page.sessions.remove(row)
    }

    // One page per session, of which only the opened one is built, so its editors get their row as the list's did.
    Repeater {
        id: sessionPages
        model: page.sessions
        onItemRemoved: Qt.callLater(page.closeIfGone)

        delegate: Loader {
            id: pageLoader

            required property int index
            required property var model
            required property string sessionId

            Layout.fillWidth: true
            Layout.fillHeight: true
            active: pageLoader.sessionId !== "" && pageLoader.sessionId === page.openedSession
            visible: active

            sourceComponent: SessionPage {
                id: shown
                sessionsPage: page
                session: pageLoader.model
                rowIndex: pageLoader.index
                Component.onCompleted: page.shownPage = shown
                Component.onDestruction: {
                    if (page.shownPage === shown)
                        page.shownPage = null;
                }
            }
        }
    }
}
