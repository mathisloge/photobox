// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QObject>
#include <QQmlEngine>
#include <Pbox/Ui/CollagePreviewProvider.hpp>
#include <Pbox/Ui/GuestTranslation.hpp>
#include <Pbox/Ui/QrImageProvider.hpp>
#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest/quicktest.h>

// The guest and bridge modules are static, so their plugins are linked in.
Q_IMPORT_QML_PLUGIN(Photobox_GuestPlugin)
Q_IMPORT_QML_PLUGIN(Photobox_BridgePlugin)
Q_IMPORT_QML_PLUGIN(Photobox_AdminPlugin)

namespace
{
// The tests see real QR codes, as the app does.
class Setup : public QObject
{
    Q_OBJECT

  public Q_SLOTS:
    void applicationAvailable()
    {
        Pbox::Ui::installGuestTranslation(*QCoreApplication::instance());
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        // The engine takes ownership of the provider.
        auto *codes = new Pbox::Ui::QrImageProvider; // NOLINT(cppcoreguidelines-owning-memory)
        engine->addImageProvider(QString::fromLatin1(Pbox::Ui::QrImageProvider::kProviderId), codes);
        auto *collages = new Pbox::Ui::CollagePreviewProvider; // NOLINT(cppcoreguidelines-owning-memory)
        engine->addImageProvider(QString::fromLatin1(Pbox::Ui::CollagePreviewProvider::kProviderId), collages);
    }
};
} // namespace

QUICK_TEST_MAIN_WITH_SETUP(GuestUi, Setup)

#include "main.moc"
