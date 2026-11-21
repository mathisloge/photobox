// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// One camera setting, with the control that fits its kind.
RowLayout {
    id: row

    required property var camera
    // id, label, kind, value, choices and readOnly, as CameraPageModel lists them.
    required property var modelData
    // The camera has a value the event does not save yet.
    property bool changed: false
    readonly property var choices: Array.from(modelData.choices)

    function give(value) {
        if (value !== row.modelData.value)
            row.camera.apply(row.modelData.id, value);
    }

    // The label is the camera's own, so it is never read as markup.
    FieldLabel {
        objectName: "settingLabel"
        Layout.preferredWidth: 160
        changed: row.changed
        text: row.modelData.label
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    Loader {
        Layout.fillWidth: true
        enabled: !row.modelData.readOnly
        sourceComponent: {
            switch (row.modelData.kind) {
            case 0:
                return choiceControl;
            case 1:
                return toggleControl;
            case 2:
                // A camera may report a range without its steps, and then only a number can be typed.
                return row.choices.length > 0 ? rangeControl : textControl;
            case 4:
                return actionControl;
            default:
                return textControl;
            }
        }
    }

    Component {
        id: choiceControl
        ComboBox {
            objectName: "choice"
            model: row.choices
            currentIndex: row.choices.indexOf(row.modelData.value)
            // A camera may report a value outside its choices, such as in a fully automatic mode.
            displayText: row.modelData.value
            onActivated: index => row.give(row.choices[index])
        }
    }
    Component {
        id: toggleControl
        Switch {
            objectName: "toggle"
            checked: row.modelData.value === "1"
            onToggled: row.give(checked ? "1" : "0")
        }
    }
    Component {
        id: rangeControl
        RowLayout {
            Slider {
                id: slider
                objectName: "range"
                Layout.fillWidth: true
                from: 0
                to: row.choices.length - 1
                stepSize: 1
                snapMode: Slider.SnapAlways
                value: row.choices.indexOf(row.modelData.value)
                // Every step would be a request to the camera, so only the place it is let go counts.
                // A value outside the steps rests on the first one, which a mere tap must not send.
                onPressedChanged: {
                    if (!pressed && Math.round(value) !== Math.max(row.choices.indexOf(row.modelData.value), 0))
                        row.give(row.choices[Math.round(value)]);
                }
            }
            Label {
                text: row.modelData.value
                textFormat: Text.PlainText
            }
        }
    }
    Component {
        id: textControl
        TextField {
            objectName: "text"
            text: row.modelData.value
            function showCameraValue() {
                text = Qt.binding(() => row.modelData.value);
            }

            // Only Return sends it. Focus also goes when a new list replaces the rows, with half a word in the field.
            // The field then shows what the camera has, until the camera says it took the new value.
            onAccepted: {
                row.give(text);
                showCameraValue();
            }
            onActiveFocusChanged: {
                if (!activeFocus)
                    showCameraValue();
            }
        }
    }
    Component {
        id: actionControl
        Button {
            objectName: "action"
            text: qsTr("Scharfstellen")
            onClicked: row.camera.focusNow()
        }
    }
}
