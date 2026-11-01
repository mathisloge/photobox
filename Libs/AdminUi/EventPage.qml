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
            text: page.admin.eventDate
            validator: RegularExpressionValidator {
                regularExpression: /^$|^\d{4}-\d{2}-\d{2}$/
            }
            onEditingFinished: page.admin.eventDate = text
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
            text: qsTr("Wartezeit vor dem Druck in Sekunden")
        }
        SpinBox {
            objectName: "printConfirmDelay"
            from: 1
            to: 60
            value: page.admin.printConfirmDelay
            onValueModified: page.admin.printConfirmDelay = value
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
                textRole: "name"
                valueRole: "id"
            }
            Button {
                text: qsTr("Wechseln")
                enabled: events.currentValue !== undefined && events.currentValue !== page.admin.currentEvent
                onClicked: page.admin.switchEvent(events.currentValue, page.replaceBroken)
            }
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
            TextField {
                id: newDate
                placeholderText: "2026-11-14"
                validator: RegularExpressionValidator {
                    regularExpression: /^$|^\d{4}-\d{2}-\d{2}$/
                }
            }
            Button {
                text: qsTr("Anlegen")
                enabled: newName.text !== ""
                onClicked: page.admin.createEvent(newName.text, newDate.text, page.replaceBroken)
            }
        }
    }
}
