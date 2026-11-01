// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

// What is wrong with the field above it. The message may quote a file, so it is never read as markup.
Label {
    visible: text !== ""
    color: "red"
    wrapMode: Text.Wrap
    textFormat: Text.PlainText
}
