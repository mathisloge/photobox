// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The event's name, date and timings, and switching to another event or a new one.
ScrollView {
    id: page

    required property var admin
    property bool replaceBroken: false

    // Re-read whenever the problems change, so each field shows its own.
    function problem(field) {
        page.admin.problems;
        return page.admin.problemFor(field);
    }

    // Two events may share a name, so the date tells them apart.
    function eventLabel(event) {
        return event.date === "" ? event.name : event.name + " (" + event.date + ")";
    }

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
            text: page.admin.eventName
            onTextEdited: page.admin.eventName = text
        }
        Label {
            visible: text !== ""
            color: "red"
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
            text: page.admin.eventDate
            onTextEdited: page.admin.eventDate = text
        }
        Label {
            visible: text !== ""
            color: "red"
            text: page.problem("date")
        }

        Label {
            text: qsTr("Countdown in Sekunden")
        }
        SpinBox {
            objectName: "countdown"
            from: 0
            to: 60
            value: page.admin.countdown
            onValueModified: page.admin.countdown = value
        }
        Label {
            visible: text !== ""
            color: "red"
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
            value: page.admin.previewDuration
            onValueModified: page.admin.previewDuration = value
        }
        Label {
            visible: text !== ""
            color: "red"
            text: page.problem("preview_duration")
        }

        Label {
            text: qsTr("Wartezeit vor dem Druck in Sekunden")
        }
        SpinBox {
            objectName: "printConfirmDelay"
            from: 1
            to: 60
            value: page.admin.printConfirmDelay
            onValueModified: page.admin.printConfirmDelay = value
        }
        Label {
            visible: text !== ""
            color: "red"
            text: page.problem("print_confirm_delay")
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
                // It starts on the running event, and follows it after a switch.
                currentIndex: {
                    events.count;
                    return events.indexOfValue(page.admin.currentEvent);
                }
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
                text: qsTr("Wechseln")
                enabled: events.currentValue !== undefined && events.currentValue !== page.admin.currentEvent
                onClicked: page.admin.switchEvent(events.currentValue, page.replaceBroken)
            }
        }
        Label {
            text: qsTr("Nicht übernommene Änderungen gehen beim Wechseln verloren.")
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
                // The fields are cleared, so a second tap does not make the same event again.
                onClicked: {
                    page.admin.createEvent(newName.text, newDate.text, page.replaceBroken);
                    newName.clear();
                    newDate.clear();
                }
            }
        }
    }
}
