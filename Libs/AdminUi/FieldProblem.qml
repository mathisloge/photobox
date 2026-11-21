// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit

// What is wrong with the field above it. The message may quote a file, so it is never read as markup.
Label {
    visible: text !== ""
    StyleVariation.variations: ["danger"]
    wrapMode: Text.Wrap
    textFormat: Text.PlainText
}
