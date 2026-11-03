// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The warm sheet everything lies on, a little lighter where the light falls on it.
Rectangle {
    id: root

    required property color paper

    Accessible.ignored: true
    gradient: Gradient {
        GradientStop {
            position: 0.0
            color: Qt.lighter(root.paper, 1.05)
        }
        GradientStop {
            position: 0.5
            color: root.paper
        }
    }
}
