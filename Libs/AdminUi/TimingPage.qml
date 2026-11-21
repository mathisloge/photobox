// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// How long each step of a session takes, from the countdown to the wait for the next collage photo.
AdminPage {
    id: page

    readonly property var event: page.admin.event

    title: qsTr("Ablauf")
    group: qsTr("Vorbereitung")
    section: page.event.timingSection
    claims: ["countdown", "preview_duration", "print_confirm_delay", "download_duration", "shot_preview_duration",
        "next_shot_timeout", "capture_timeout"]

    FieldLabel {
        objectName: "countdownLabel"
        text: qsTr("Countdown in Sekunden")
        changed: page.isChanged("countdown")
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
        Layout.fillWidth: true
        text: page.problem("countdown")
    }

    FieldLabel {
        objectName: "previewDurationLabel"
        text: qsTr("Anzeige des Fotos in Sekunden")
        changed: page.isChanged("preview_duration")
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
        Layout.fillWidth: true
        text: page.problem("preview_duration")
    }

    FieldLabel {
        objectName: "printConfirmDelayLabel"
        text: qsTr("Wartezeit vor dem Druck in Sekunden")
        changed: page.isChanged("print_confirm_delay")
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
        Layout.fillWidth: true
        text: page.problem("print_confirm_delay")
    }

    FieldLabel {
        objectName: "downloadDurationLabel"
        text: qsTr("Zeit zum Herunterladen aufs Handy in Sekunden")
        changed: page.isChanged("download_duration")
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
        Layout.fillWidth: true
        text: page.problem("download_duration")
    }

    FieldLabel {
        objectName: "shotPreviewDurationLabel"
        text: qsTr("Anzeige jedes Collage-Fotos in Sekunden")
        changed: page.isChanged("shot_preview_duration")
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
        Layout.fillWidth: true
        text: page.problem("shot_preview_duration")
    }

    FieldLabel {
        objectName: "nextShotTimeoutLabel"
        text: qsTr("Wartezeit auf das nächste Collage-Foto in Sekunden")
        changed: page.isChanged("next_shot_timeout")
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
        Layout.fillWidth: true
        text: page.problem("next_shot_timeout")
    }

    FieldLabel {
        objectName: "captureTimeoutLabel"
        text: qsTr("Wartezeit auf das Foto der Kamera in Sekunden")
        changed: page.isChanged("capture_timeout")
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
        Layout.fillWidth: true
        text: page.problem("capture_timeout")
    }
}
