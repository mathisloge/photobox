// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit

// The box's paper look with finger-sized controls, shared by every page of the admin menu.
Style {
    id: style

    property color paper: "#F2E9DC"
    property color ink: "#2B1D17"
    property color accent: "#C2185B"
    // Red dots, devices in Error and the "danger" variation.
    property color alarm: "#C62828"

    readonly property real touch: 56
    // A device's health dot on the status page, and the rail's red dot, which says a device of that page is in Error.
    readonly property int dotType: 1
    // The mark next to a field caption whose value was edited and not saved yet.
    readonly property int changedMarkType: 2
    // A card on a page, such as a session in the list, a guest warning or a device on the status page.
    readonly property int cardType: 3
    readonly property color sheet: Qt.lighter(paper, 1.06)
    readonly property color line: Qt.alpha(ink, 0.25)

    themeName: "Light"

    control {
        spacing: 12
        padding: 12
        background {
            radius: 14
            height: style.touch
            border.width: 2
        }
        indicator {
            width: 32
            height: 32
            radius: 8
            border.width: 2
        }
        handle {
            width: 32
            height: 32
            radius: 16
            border.width: 2
        }
    }

    // A Label is not a control, so it takes none of the controls' padding.
    label {
        padding: 0
    }

    button {
        background.width: 160
        pressed.background.scale: 0.96
    }

    // The arrows sit in the middle of their 56 px buttons, big enough to read from where the admin stands.
    spinBox {
        background.width: 220
        indicator.width: style.touch
        indicator.foreground.width: 20
        indicator.foreground.height: 20
    }

    // The whole box opens the list, so its arrow is no button of its own.
    comboBox {
        background.width: 320
        indicator {
            width: style.touch
            border.width: 0
            foreground.width: 20
            foreground.height: 20
        }
    }

    textField {
        background.width: 320
    }

    checkBox {
        indicator {
            width: 40
            height: 40
        }
    }

    switchControl {
        indicator {
            width: 72
            height: 40
            radius: 20
            foreground.radius: 20
        }
        handle {
            width: 34
            height: 34
            radius: 17
        }
    }

    slider {
        indicator.height: 12
        indicator.radius: 6
        handle {
            width: 40
            height: 40
            radius: 20
        }
    }

    // A scroll view is no control, so it keeps no room around its content.
    scrollView {
        padding: 0
    }

    // The control sizes would make the scroll bars as big as a button, and they take room from the page.
    scrollBar {
        padding: 0
        background {
            width: 16
            height: 16
            border.width: 0
            radius: 0
        }
        indicator {
            width: 16
            height: 16
            border.width: 0
            radius: 0
        }
    }

    itemDelegate {
        background {
            radius: 12
            height: 52
            border.width: 0
        }
    }

    CustomControl {
        controlType: style.dotType
        background {
            width: 16
            height: 16
            radius: 8
            border.width: 0
        }
    }

    CustomControl {
        controlType: style.changedMarkType
        background {
            width: 10
            height: 10
            radius: 5
            border.width: 0
        }
    }

    CustomControl {
        controlType: style.cardType
        background {
            radius: 14
            border.width: 2
        }
    }

    light: Theme {
        applicationWindow.background.color: style.paper
        pane.background.color: style.paper
        pane.background.border.width: 0
        pane.background.radius: 0
        control {
            text.color: style.ink
            background.color: style.sheet
            background.border.color: style.line
            indicator.color: style.sheet
            indicator.border.color: style.line
            indicator.foreground.color: style.accent
            handle.color: style.sheet
            handle.border.color: style.line
            hovered.background.color: Qt.darker(style.sheet, 1.04)
            disabled.text.color: Qt.alpha(style.ink, 0.4)
        }
        button {
            pressed.background.color: Qt.darker(style.sheet, 1.1)
        }
        // The arrows are ink on the button. The accent fill every other indicator takes would hide them.
        spinBox {
            indicator.foreground.color: "transparent"
            indicator.foreground.image.color: style.ink
        }
        comboBox {
            indicator.color: "transparent"
            indicator.foreground.color: "transparent"
            indicator.foreground.image.color: style.ink
        }
        // A white check on the accent, inside the box's rounded corners.
        checkBox {
            indicator.foreground.radius: 6
            indicator.foreground.image.color: "white"
        }
        switchControl {
            checked.indicator.foreground.color: style.accent
        }
        slider {
            indicator.color: style.line
            indicator.foreground.color: style.accent
        }
        // The variations name the control group, not the button's. A Button made by a delegate or a loader
        // reads its variations before it knows it is a button, and then only the control group reaches it.
        // Only buttons carry "primary". A label or a check box with "danger" has no background to show the border.
        StyleVariation {
            name: "primary"
            control.background.color: style.accent
            control.background.border.color: style.accent
            control.text.color: "white"
            control.hovered.background.color: Qt.darker(style.accent, 1.1)
            control.pressed.background.color: Qt.darker(style.accent, 1.2)
            // A main action that cannot be taken now fades, so it never looks ready.
            control.disabled.background.color: Qt.alpha(style.accent, 0.35)
            control.disabled.background.border.color: Qt.alpha(style.accent, 0.35)
            control.disabled.text.color: Qt.alpha("white", 0.8)
        }
        StyleVariation {
            name: "danger"
            control.background.border.color: style.alarm
            control.text.color: style.alarm
            control.disabled.background.border.color: Qt.alpha(style.alarm, 0.4)
            control.disabled.text.color: Qt.alpha(style.alarm, 0.4)
            checkBox.indicator.border.color: style.alarm
        }
        CustomControl {
            controlType: style.dotType
            background.color: style.alarm
        }
        CustomControl {
            controlType: style.changedMarkType
            background.color: style.accent
        }
        CustomControl {
            controlType: style.cardType
            background.color: style.sheet
            background.border.color: style.line
            pressed.background.color: Qt.darker(style.sheet, 1.1)
        }
        itemDelegate {
            background.color: "transparent"
            text.color: style.ink
            checked.background.color: Qt.alpha(style.accent, 0.14)
            checked.text.color: style.accent
        }
    }
}
