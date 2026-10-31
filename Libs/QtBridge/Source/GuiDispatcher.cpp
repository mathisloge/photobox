// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/GuiDispatcher.hpp"
#include <QMetaObject>
#include <utility>

namespace Pbox::Ui
{
GuiDispatcher::GuiDispatcher(QObject *context)
    : context_{context}
{}

void GuiDispatcher::post(std::move_only_function<void()> task) const
{
    // Qt drops queued calls whose context object has been deleted.
    QMetaObject::invokeMethod(context_.data(), std::move(task), Qt::QueuedConnection);
}
} // namespace Pbox::Ui
