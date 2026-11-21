// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit

// A thin line between the parts of a page. The style gives a MenuSeparator a control's box, which reads as a field.
Rectangle {
    objectName: "divider"
    implicitHeight: 2
    color: StyleKit.style.line
}
