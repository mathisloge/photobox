// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

Image {
    asynchronous: true
    cache: false
    fillMode: Image.PreserveAspectFit
    sourceSize.width: width
    sourceSize.height: height
}
