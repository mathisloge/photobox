// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts
import QtMultimedia

// The live view next to the camera's settings, so a change shows at once. The values are saved with the event.
AdminPage {
    id: page

    // Carries the camera's frames. The guest screen gets it back once this page hides.
    property var liveView: null
    readonly property var camera: page.admin.camera

    title: qsTr("Kamera")
    group: qsTr("Am Abend")
    section: page.camera.section
    deviceKinds: [0]
    claims: ["camera"]
    scrolls: false
    // The settings may differ from last time, such as after the camera was swapped.
    onVisibleChanged: {
        if (visible)
            page.camera.refresh();
    }

    Binding {
        target: page.liveView
        property: "videoSink"
        value: video.videoSink
        when: page.visible && page.liveView !== null
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 12

        VideoOutput {
            id: video
            objectName: "liveView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            fillMode: VideoOutput.PreserveAspectFit
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1

            FieldProblem {
                objectName: "cameraProblem"
                Layout.fillWidth: true
                text: page.camera.problem
            }
            // The page follows the camera on its own. This is for a camera that answers differently without going away.
            Button {
                objectName: "refreshCamera"
                text: qsTr("Aktualisieren")
                onClicked: page.camera.refresh()
            }
            FieldProblem {
                objectName: "keepingFails"
                Layout.fillWidth: true
                text: page.camera.keepingFails ? qsTr("Diese Kamera kann die Fotos nicht auf ihrer Speicherkarte behalten. Sie werden nach dem Laden gelöscht.") : ""
            }
            ScrollView {
                id: scroll
                objectName: "settingScroll"
                Layout.fillWidth: true
                Layout.fillHeight: true
                // A page takes the width it is given. Its implicit width would loop with the scroll bar's room.
                implicitWidth: 0
                contentWidth: availableWidth
                // The style draws its scroll bars even when all fits. The rows take the width, so none runs sideways.
                ScrollBar.horizontal.visible: false
                ScrollBar.vertical.visible: scroll.contentHeight > scroll.availableHeight

                ColumnLayout {
                    width: scroll.availableWidth
                    spacing: 8

                    Repeater {
                        objectName: "settingList"
                        model: page.camera.settings

                        delegate: CameraSettingRow {
                            id: settingRow
                            Layout.fillWidth: true
                            camera: page.camera
                            changed: page.isChanged("camera." + settingRow.modelData.id)
                        }
                    }
                }
            }
        }
    }
}
