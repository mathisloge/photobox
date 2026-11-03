// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/GuestTranslation.hpp"
#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>
#include <QtLogging>

namespace Pbox::Ui
{
void installGuestTranslation(QCoreApplication &app)
{
    // The application owns it, and it has to live as long as the screens do.
    auto *translator = new QTranslator{&app}; // NOLINT(cppcoreguidelines-owning-memory)
    // A box in a language that is not shipped shows German, which is what the screens are written in.
    const auto prefix = QStringLiteral(":/i18n/photobox_guest_de");
    if (translator->load(
            QLocale::system(), QStringLiteral("photobox_guest"), QStringLiteral("_"), QStringLiteral(":/i18n")) or
        translator->load(prefix))
    {
        QCoreApplication::installTranslator(translator);
    }
    else
    {
        // Guests still see every text, only "1 Kopien" reads wrong.
        qWarning("The translation of the guest screens is missing");
    }
}
} // namespace Pbox::Ui
