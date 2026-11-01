// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest/quicktest.h>

// The admin module is static, so its plugin is linked in.
Q_IMPORT_QML_PLUGIN(Photobox_AdminPlugin)

QUICK_TEST_MAIN(AdminUi)
