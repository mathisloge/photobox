// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QPointer>
#include <functional>

namespace Pbox::Ui
{
/**
 * Moves work from core threads onto the thread of a Qt object.
 *
 * Tasks posted after the object is gone are dropped, so a late core update
 * cannot touch a destroyed view model.
 */
class GuiDispatcher
{
  public:
    explicit GuiDispatcher(QObject *context);

    /// Thread-safe.
    void post(std::move_only_function<void()> task) const;

  private:
    QPointer<QObject> context_;
};

} // namespace Pbox::Ui
