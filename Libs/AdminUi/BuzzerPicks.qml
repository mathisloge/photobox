// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Qt.labs.StyleKit

// Which buzzers start a session, from the box's and any the session names that the box does not know.
// A buzzer the box lost is marked as missing until it is taken out here.
Flow {
    id: picks

    // A row of the session model, or anything else with a list of triggers to read and write.
    required property var session
    required property list<string> buzzerIds
    // A row being removed loses its model for a moment.
    readonly property var triggers: Array.from(session?.triggers ?? [])
    // Shown so the admin can take them out. A tap on another box keeps them.
    readonly property var unknownTriggers: triggers.filter(trigger => !buzzerIds.includes(trigger))

    spacing: 8

    Component {
        id: pick
        CheckBox {
            required property string modelData
            readonly property bool missing: !picks.buzzerIds.includes(modelData)

            objectName: "buzzer-" + modelData
            text: missing ? qsTr("%1 (fehlt)", "a buzzer the box does not have").arg(modelData) : modelData
            StyleVariation.variations: missing ? ["danger"] : []
            checked: picks.triggers.includes(modelData)
            onToggled: {
                const others = picks.triggers.filter(trigger => trigger !== modelData);
                picks.session.triggers = checked ? [...others, modelData] : others;
            }
        }
    }

    Repeater {
        model: picks.buzzerIds
        delegate: pick
    }
    Repeater {
        model: picks.unknownTriggers
        delegate: pick
    }
}
