// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/Backend.hpp"
#include <QJSEngine>
#include <QQmlEngine>

namespace Pbox::Ui
{
namespace
{
Backend *instance{nullptr}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
}

Backend::Backend(GuestViewModel &guest, AdminViewModel &admin, QObject *parent)
    : QObject{parent}
    , guest_{guest}
    , admin_{admin}
{}

GuestViewModel *Backend::guest()
{
    return &guest_;
}

AdminViewModel *Backend::admin()
{
    return &admin_;
}

void Backend::setInstance(Backend *backend)
{
    instance = backend;
}

Backend *Backend::create(QQmlEngine * /*qml_engine*/, QJSEngine * /*js_engine*/)
{
    if (instance == nullptr)
    {
        qFatal("Backend::setInstance() must be called before QML is loaded");
    }
    // main() owns the backend, so the QML engine must not delete it.
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}
} // namespace Pbox::Ui
