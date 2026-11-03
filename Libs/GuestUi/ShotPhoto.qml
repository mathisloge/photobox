// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// An instant photo of a shot. The provider keeps only so many previews, so a shot it lost
// is simply not shown, and a shot still loading shows no empty frame.
InstantPhoto {
    id: root

    property string source
    // A new size loads the picture anew, so a photo that moves decodes at one size for its whole flight.
    property real decodeWidth: width
    property real decodeHeight: height
    readonly property alias status: shotImage.status
    readonly property bool loaded: status === Image.Ready
    // A guess until the picture has loaded, while the photo does not show anyway.
    readonly property real pictureAspect: shotImage.implicitHeight > 0 ? shotImage.implicitWidth / shotImage.implicitHeight : 1.5

    visible: loaded

    Image {
        id: shotImage
        anchors.fill: parent
        source: root.source
        asynchronous: true
        // Qt only draws the part that fits, so no clip is needed, which would be costly when tilted.
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: root.decodeWidth
        sourceSize.height: root.decodeHeight
    }
}
