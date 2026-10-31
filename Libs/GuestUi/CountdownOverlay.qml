// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

Label {
    property int value

    visible: value > 0
    text: value
    color: "white"
    font.pixelSize: 240
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
}
