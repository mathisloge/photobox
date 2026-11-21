// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// One session's own page: its name and colour, its prints, its collage and its buzzers.
// It saves through the Sessions page's bar, which holds the session's section while this page shows.
ColumnLayout {
    id: sessionPage

    // The Sessions page, which looks the problems and the changes up and leads back to the list.
    required property var sessionsPage
    // A row of the session model, or anything else with the same roles to read and write.
    required property var session
    required property int rowIndex
    readonly property var admin: sessionPage.sessionsPage.admin
    readonly property string prefix: "sessions[" + sessionPage.rowIndex + "]"
    // Only this session's problems are listed here. The rail still marks any session's.
    readonly property list<string> claims: [sessionPage.prefix]
    // The storyboard's session colours.
    readonly property var swatches: ["#c2185b", "#7b5e57", "#1565c0", "#2e7d32", "#ef6c00", "#6a1b9a"]

    function field(name) {
        return sessionPage.prefix + "." + name;
    }

    objectName: "sessionPage"
    spacing: 12

    // A template being copied lands on this page, so the way back waits until it is in place.
    Button {
        objectName: "backToSessions"
        text: qsTr("Zurück zu den Sessions")
        enabled: !sessionPage.admin.importing
        onClicked: sessionPage.sessionsPage.closeSession()
    }

    Flickable {
        id: flick
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: width
        contentHeight: fields.implicitHeight
        // The style draws a scroll bar even when the content fits.
        ScrollBar.vertical: ScrollBar {
            id: scrollBar
            visible: flick.contentHeight > flick.height
        }

        ColumnLayout {
            id: fields
            // The scroll bar lies over the content, so the fields leave it room.
            width: flick.width - (scrollBar.visible ? scrollBar.width + 8 : 0)
            spacing: 12

            Label {
                objectName: "generalHeader"
                text: qsTr("Allgemein")
                font.pixelSize: 26
                font.bold: true
            }
            FieldLabel {
                objectName: "nameLabel"
                text: qsTr("Name")
                changed: sessionPage.sessionsPage.isChanged(sessionPage.field("name"))
            }
            TextField {
                objectName: "sessionName"
                Layout.fillWidth: true
                text: sessionPage.session?.name ?? ""
                onTextEdited: sessionPage.session.name = text
            }
            FieldProblem {
                objectName: "nameProblem"
                Layout.fillWidth: true
                text: sessionPage.sessionsPage.problem(sessionPage.field("name"))
            }
            FieldLabel {
                objectName: "colorLabel"
                text: qsTr("Farbe")
                changed: sessionPage.sessionsPage.isChanged(sessionPage.field("color"))
            }
            RowLayout {
                spacing: 12

                Repeater {
                    model: sessionPage.swatches
                    // Big enough for a finger, and the chosen one has a ring in the ink, which shows on every colour.
                    delegate: Rectangle {
                        id: swatch

                        required property string modelData
                        readonly property bool chosen: Qt.colorEqual(sessionPage.session?.color ?? "transparent", modelData)

                        objectName: "swatch"
                        Layout.preferredWidth: 56
                        Layout.preferredHeight: 56
                        radius: 28
                        color: modelData
                        border.width: chosen ? 6 : 0
                        border.color: inkStyle.text.color
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: qsTr("Farbe %1").arg(modelData)
                        Accessible.checked: chosen
                        TapHandler {
                            onTapped: sessionPage.session.color = swatch.modelData
                        }
                        StyleReader {
                            id: inkStyle
                            controlType: StyleReader.Label
                        }
                    }
                }
            }
            FieldProblem {
                objectName: "colorProblem"
                Layout.fillWidth: true
                text: sessionPage.sessionsPage.problem(sessionPage.field("color"))
            }

            Label {
                objectName: "printHeader"
                Layout.topMargin: 12
                text: qsTr("Drucken")
                font.pixelSize: 26
                font.bold: true
            }
            FieldLabel {
                objectName: "printLabel"
                text: qsTr("Druck nach dem Foto")
                changed: sessionPage.sessionsPage.isChanged(sessionPage.field("print"))
            }
            ComboBox {
                objectName: "printMode"
                model: [qsTr("Kein Druck"), qsTr("Auf Wunsch"), qsTr("Immer")]
                currentIndex: sessionPage.session?.printMode ?? 1
                onActivated: index => sessionPage.session.printMode = index
            }
            FieldProblem {
                objectName: "printProblem"
                Layout.fillWidth: true
                text: sessionPage.sessionsPage.problem(sessionPage.field("print"))
            }
            FieldLabel {
                objectName: "copiesLabel"
                text: qsTr("Höchstens so viele Kopien")
                changed: sessionPage.sessionsPage.isChanged(sessionPage.field("max_copies"))
            }
            SpinBox {
                objectName: "maxCopies"
                from: 1
                to: 10
                value: sessionPage.session?.maxCopies ?? 1
                onValueModified: sessionPage.session.maxCopies = value
            }
            FieldProblem {
                objectName: "copiesProblem"
                Layout.fillWidth: true
                text: sessionPage.sessionsPage.problem(sessionPage.field("max_copies"))
            }

            Label {
                objectName: "collageHeader"
                Layout.topMargin: 12
                text: qsTr("Collage")
                font.pixelSize: 26
                font.bold: true
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                FieldLabel {
                    objectName: "collageLabel"
                    text: qsTr("Vorlage")
                    changed: sessionPage.sessionsPage.isChanged(sessionPage.field("collage"))
                }
                // It takes the free room and gives way, because a template's name can be long.
                Label {
                    objectName: "templateName"
                    Layout.fillWidth: true
                    text: (sessionPage.session?.isCollage ?? false) ? sessionPage.session.templateFile : qsTr("Keine, ein einzelnes Foto")
                    elide: Text.ElideMiddle
                    textFormat: Text.PlainText
                    opacity: 0.7
                }
            }
            CollageEditor {
                objectName: "collageEditor"
                Layout.fillWidth: true
                admin: sessionPage.admin
                session: sessionPage.session
                rowIndex: sessionPage.rowIndex
                templateProblem: sessionPage.sessionsPage.problem(sessionPage.field("collage.template_file"))
                slotsProblem: sessionPage.sessionsPage.problem(sessionPage.field("collage.slots"))
            }

            Label {
                objectName: "buzzerHeader"
                Layout.topMargin: 12
                text: qsTr("Buzzer")
                font.pixelSize: 26
                font.bold: true
            }
            FieldLabel {
                objectName: "buzzerLabel"
                text: qsTr("Diese Buzzer starten die Session")
                changed: sessionPage.sessionsPage.isChanged(sessionPage.field("triggers"))
            }
            BuzzerPicks {
                objectName: "buzzerPicks"
                Layout.fillWidth: true
                session: sessionPage.session
                buzzerIds: sessionPage.admin.box.buzzerIds
            }
            // A problem points at a trigger by its place in the session's list.
            Repeater {
                model: sessionPage.session?.triggers ?? []
                delegate: FieldProblem {
                    required property int index

                    objectName: "triggerProblem"
                    Layout.fillWidth: true
                    text: sessionPage.sessionsPage.problem(sessionPage.field("triggers[" + index + "]"))
                }
            }
        }
    }
}
