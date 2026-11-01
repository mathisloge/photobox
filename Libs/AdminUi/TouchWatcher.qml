// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Lies above other items and says when anything under it is pressed. Controls take their presses before a
// handler below them sees one, and a PointHandler only watches, so the presses still reach them.
Item {
    id: watcher

    signal touched

    PointHandler {
        onActiveChanged: {
            if (active)
                watcher.touched();
        }
    }
}
