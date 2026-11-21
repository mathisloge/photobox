// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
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

    // The list is an argument, so a binding follows a new list too, also one of the same length.
    function indexWhere(list, role, value) {
        return list.findIndex(entry => entry[role] === value);
    }

    function textWhere(list, role, value, textRole, otherwise) {
        const entry = list.find(item => item[role] === value);
        return entry ? entry[textRole] : otherwise;
    }

    // A page takes the width it is given. Its implicit width would loop with the scroll bar's room.
    implicitWidth: 0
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
                    // The ComboBox moves its own index when a new list comes, so what it shows is looked up instead.
                    currentIndex: page.indexWhere(page.box.printerQueues, "name", page.box.printerDestination)
                    displayText: page.textWhere(page.box.printerQueues, "name", page.box.printerDestination, "description", qsTr("Keiner gewählt"))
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
                currentIndex: page.indexWhere(page.box.paperSizes, "media", page.box.paperSize)
                displayText: page.textWhere(page.box.paperSizes, "media", page.box.paperSize, "label", qsTr("Wie der Drucker es vorgibt"))
                onActivated: page.box.choosePaper(paper.currentValue)
            }
            // CUPS and the printer give this reason, so it is shown as it comes, never as markup.
            Label {
                objectName: "printerProblem"
                Layout.fillWidth: true
                visible: text !== ""
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                StyleVariation.variations: ["danger"]
                text: page.box.printerProblem
            }
        }
    }
}
