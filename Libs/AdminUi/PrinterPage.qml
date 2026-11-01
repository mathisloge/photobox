// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The printer the box prints to, chosen from the CUPS queues, and the paper it prints on.
ScrollView {
    id: page

    required property var admin
    readonly property var box: admin.box
    readonly property var fieldProblems: admin.fieldProblems

    function problem(field) {
        return page.fieldProblems[field] ?? "";
    }

    contentWidth: availableWidth
    // Printers come and go while the box runs, so the lists are read whenever the page shows.
    onVisibleChanged: {
        if (visible)
            page.box.refreshPrinters();
    }

    ColumnLayout {
        width: page.availableWidth
        spacing: 12

        Switch {
            objectName: "printerEnabled"
            text: qsTr("Drucken")
            checked: page.box.printerEnabled
            onToggled: page.box.printerEnabled = checked
        }
        ColumnLayout {
            objectName: "printerFields"
            Layout.fillWidth: true
            visible: page.box.printerEnabled
            spacing: 8

            Label {
                text: qsTr("Drucker in CUPS")
            }
            RowLayout {
                Layout.fillWidth: true
                ComboBox {
                    id: queues
                    objectName: "queues"
                    Layout.fillWidth: true
                    model: page.box.printerQueues
                    textRole: "description"
                    valueRole: "name"
                    currentIndex: queues.count > 0 ? queues.indexOfValue(page.box.printerDestination) : -1
                    displayText: queues.currentIndex < 0 ? qsTr("Keiner gewählt") : queues.currentText
                    onActivated: page.box.printerDestination = queues.currentValue
                }
                Button {
                    objectName: "refreshPrinters"
                    text: qsTr("Aktualisieren")
                    onClicked: page.box.refreshPrinters()
                }
            }
            Label {
                objectName: "noQueues"
                Layout.fillWidth: true
                visible: queues.count === 0
                wrapMode: Text.Wrap
                text: qsTr("CUPS kennt keine Drucker. Drucker werden mit den Werkzeugen von CUPS eingerichtet.")
            }

            Label {
                text: qsTr("Oder die Adresse eines Druckers, den CUPS nicht kennt")
            }
            TextField {
                objectName: "printerDestination"
                Layout.fillWidth: true
                placeholderText: "ipp://drucker.local/ipp/print"
                text: page.box.printerDestination
                onEditingFinished: page.box.printerDestination = text
            }
            FieldProblem {
                Layout.fillWidth: true
                text: page.problem("printer.destination")
            }

            Label {
                text: qsTr("Papier")
            }
            ComboBox {
                id: paper
                objectName: "paperSizes"
                Layout.fillWidth: true
                model: page.box.paperSizes
                textRole: "label"
                valueRole: "media"
                currentIndex: paper.count > 0 ? paper.indexOfValue(page.box.paperSize) : -1
                displayText: paper.currentIndex < 0 ? qsTr("Wie der Drucker es vorgibt") : paper.currentText
                onActivated: page.box.choosePaper(paper.currentValue)
            }
            // CUPS and the printer give this reason, so it is shown as it comes, never as markup.
            Label {
                objectName: "printerProblem"
                Layout.fillWidth: true
                visible: text !== ""
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: "red"
                text: page.box.printerProblem
            }
        }
    }
}
