// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts
import QtMultimedia

// The live view next to the camera's settings, so a change shows at once.
RowLayout {
    id: page

    required property var admin
    // Carries the camera's frames. The guest screen gets it back once this page hides.
    property var liveView: null
    readonly property var camera: admin.camera

    spacing: 12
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
        Switch {
            objectName: "keepPhotosOnCamera"
            text: qsTr("Fotos auf der Kamera behalten")
            checked: page.admin.box.keepPhotosOnCamera
            onToggled: page.admin.box.keepPhotosOnCamera = checked
        }
        FieldProblem {
            objectName: "keepingFails"
            Layout.fillWidth: true
            text: page.camera.keepingFails ? qsTr("Diese Kamera kann die Fotos nicht auf ihrer Speicherkarte behalten. Sie werden nach dem Laden gelöscht.") : ""
        }
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            // A page takes the width it is given. Its implicit width would loop with the scroll bar's room.
            implicitWidth: 0
            contentWidth: availableWidth

            ColumnLayout {
                width: scroll.availableWidth
                spacing: 8

                Repeater {
                    objectName: "settingList"
                    model: page.camera.settings

                    delegate: CameraSettingRow {
                        Layout.fillWidth: true
                        camera: page.camera
                    }
                }
            }
        }
    }
}
