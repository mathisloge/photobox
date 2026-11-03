// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

Label {
    id: root

    required property var theme
    property int value

    visible: value > 0
    text: value
    color: root.theme.paper
    style: Text.Outline
    styleColor: Qt.alpha(root.theme.ink, 0.6)
    font.pixelSize: parent ? parent.height / 3 : 240
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
}
