// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest/quicktest.h>

// The guest and bridge modules are static, so their plugins are linked in.
Q_IMPORT_QML_PLUGIN(Photobox_GuestPlugin)
Q_IMPORT_QML_PLUGIN(Photobox_BridgePlugin)

QUICK_TEST_MAIN(GuestUi)
