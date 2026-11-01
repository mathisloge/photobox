// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>
#include "AdminViewModel.hpp"
#include "GuestViewModel.hpp"

class QQmlEngine;
class QJSEngine;

namespace Pbox::Ui
{
/**
 * The one entry point QML uses to reach the application.
 *
 * main() builds it with the real view models and registers it with
 * setInstance() before loading any QML.
 */
class Backend : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(Pbox::Ui::GuestViewModel *guest READ guest CONSTANT FINAL)
    Q_PROPERTY(Pbox::Ui::AdminViewModel *admin READ admin CONSTANT FINAL)

  public:
    Backend(GuestViewModel &guest, AdminViewModel &admin, QObject *parent = nullptr);

    GuestViewModel *guest();
    AdminViewModel *admin();

    static void setInstance(Backend *backend);
    static Backend *create(QQmlEngine *qml_engine, QJSEngine *js_engine);

  private:
    GuestViewModel &guest_;
    AdminViewModel &admin_;
};
} // namespace Pbox::Ui
