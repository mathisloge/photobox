// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// The event's name, date and timings, and switching to another event or a new one.
ScrollView {
    id: page

    required property var admin
    readonly property var event: admin.event
    property bool replaceBroken: false
    // The new event's fields clear once it runs, so a refused create keeps what was typed.
    readonly property string runningEvent: admin.currentEvent

    onRunningEventChanged: {
        newName.clear();
        newDate.clear();
    }

    // Read once per change, then each field looks its own problem up.
    readonly property var fieldProblems: admin.fieldProblems

    function problem(field) {
        return page.fieldProblems[field] ?? "";
    }

    // Two events may share a name, so the date tells them apart.
    function eventLabel(event) {
        return event.date === "" ? event.name : qsTr("%1 (%2)", "event name and date").arg(event.name).arg(event.date);
    }

    // A page takes the width it is given. Its implicit width would loop with the scroll bar's room.
    implicitWidth: 0
    contentWidth: availableWidth

    ColumnLayout {
        width: page.availableWidth
        spacing: 12

        Label {
            text: qsTr("Name")
        }
        TextField {
            objectName: "eventName"
            Layout.fillWidth: true
            text: page.event.name
            onTextEdited: page.event.name = text
        }
        FieldProblem {
            objectName: "nameProblem"
            text: page.problem("name")
        }

        Label {
            text: qsTr("Datum")
        }
        TextField {
            objectName: "eventDate"
            Layout.fillWidth: true
            placeholderText: "2026-11-14"
            // Every key goes to the view model, which keeps a half typed date and blocks Apply until it parses.
            text: page.event.date
            onTextEdited: page.event.date = text
        }
        FieldProblem {
            objectName: "dateProblem"
            text: page.problem("date")
        }

        Label {
            text: qsTr("Countdown in Sekunden")
        }
        SpinBox {
            objectName: "countdown"
            from: 0
            to: 60
            value: page.event.countdown
            onValueModified: page.event.countdown = value
        }
        FieldProblem {
            objectName: "countdownProblem"
            text: page.problem("countdown")
        }

        Label {
            text: qsTr("Anzeige des Fotos in Sekunden")
        }
        SpinBox {
            objectName: "previewDuration"
            from: 1
            to: 3600
            editable: true
            value: page.event.previewDuration
            onValueModified: page.event.previewDuration = value
        }
        FieldProblem {
            objectName: "preview_durationProblem"
            text: page.problem("preview_duration")
        }

        Label {
            text: qsTr("Wartezeit vor dem Druck in Sekunden")
        }
        SpinBox {
            objectName: "printConfirmDelay"
            from: 1
            to: 60
            value: page.event.printConfirmDelay
            onValueModified: page.event.printConfirmDelay = value
        }
        FieldProblem {
            objectName: "print_confirm_delayProblem"
            text: page.problem("print_confirm_delay")
        }

        Label {
            text: qsTr("Zeit zum Herunterladen aufs Handy in Sekunden")
        }
        SpinBox {
            objectName: "downloadDuration"
            from: 1
            to: 3600
            editable: true
            value: page.event.downloadDuration
            onValueModified: page.event.downloadDuration = value
        }
        FieldProblem {
            objectName: "download_durationProblem"
            text: page.problem("download_duration")
        }

        Label {
            text: qsTr("Anzeige jedes Collage-Fotos in Sekunden")
        }
        SpinBox {
            objectName: "shotPreviewDuration"
            from: 1
            to: 3600
            editable: true
            value: page.event.shotPreviewDuration
            onValueModified: page.event.shotPreviewDuration = value
        }
        FieldProblem {
            objectName: "shot_preview_durationProblem"
            text: page.problem("shot_preview_duration")
        }

        Label {
            text: qsTr("Wartezeit auf das nächste Collage-Foto in Sekunden")
        }
        SpinBox {
            objectName: "nextShotTimeout"
            from: 1
            to: 3600
            editable: true
            value: page.event.nextShotTimeout
            onValueModified: page.event.nextShotTimeout = value
        }
        FieldProblem {
            objectName: "next_shot_timeoutProblem"
            text: page.problem("next_shot_timeout")
        }

        Label {
            text: qsTr("Wartezeit auf das Foto der Kamera in Sekunden")
        }
        SpinBox {
            objectName: "captureTimeout"
            from: 1
            to: 3600
            editable: true
            value: page.event.captureTimeout
            onValueModified: page.event.captureTimeout = value
        }
        FieldProblem {
            objectName: "capture_timeoutProblem"
            text: page.problem("capture_timeout")
        }

        MenuSeparator {
            Layout.fillWidth: true
        }

        ThemeFields {
            objectName: "themeFields"
            Layout.fillWidth: true
            admin: page.admin
            fontProblem: page.problem("theme.title_font")
        }

        MenuSeparator {
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Anderes Event")
        }
        RowLayout {
            ComboBox {
                id: events
                objectName: "events"
                Layout.fillWidth: true
                model: page.admin.events
                valueRole: "id"
                // It starts on the running event, and follows it after a switch. A pick not yet switched to
                // goes back to the running event whenever the settings change, because nothing was switched.
                currentIndex: events.count > 0 ? events.indexOfValue(page.admin.currentEvent) : -1
                displayText: events.currentIndex < 0 ? "" : page.eventLabel(page.admin.events[events.currentIndex])
                delegate: ItemDelegate {
                    required property var modelData
                    required property int index
                    width: events.width
                    text: page.eventLabel(modelData)
                    highlighted: events.highlightedIndex === index
                }
            }
            Button {
                objectName: "switchEvent"
                text: qsTr("Wechseln")
                enabled: events.currentValue !== undefined && events.currentValue !== page.admin.currentEvent
                onClicked: page.admin.switchEvent(events.currentValue, page.replaceBroken)
            }
        }
        Label {
            text: qsTr("Nicht übernommene Änderungen gehen beim Wechseln und beim Anlegen verloren.")
            opacity: 0.7
        }

        Label {
            text: qsTr("Neues Event")
        }
        RowLayout {
            TextField {
                id: newName
                Layout.fillWidth: true
                placeholderText: qsTr("Name")
            }
            // The view model checks the date and says so under the date field.
            TextField {
                id: newDate
                placeholderText: "2026-11-14"
            }
            Button {
                text: qsTr("Anlegen")
                enabled: newName.text !== ""
                onClicked: page.admin.createEvent(newName.text, newDate.text, page.replaceBroken)
            }
        }
    }
}
