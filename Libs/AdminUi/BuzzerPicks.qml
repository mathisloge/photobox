// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// Which of the box's buzzers start a session. A trigger the box does not know stays, so nothing is lost by a tap.
Flow {
    id: picks

    // A row of the session model, or anything else with a list of triggers to read and write.
    required property var session
    required property list<string> buzzerIds

    spacing: 8

    Repeater {
        model: picks.buzzerIds
        delegate: CheckBox {
            required property string modelData

            objectName: "buzzer-" + modelData
            text: modelData
            checked: Array.from(picks.session.triggers ?? []).includes(modelData)
            onToggled: {
                const others = Array.from(picks.session.triggers ?? []).filter(trigger => trigger !== modelData);
                picks.session.triggers = checked ? [...others, modelData] : others;
            }
        }
    }
}
