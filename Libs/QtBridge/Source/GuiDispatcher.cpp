// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/GuiDispatcher.hpp"
#include <QMetaObject>
#include <atomic>
#include <memory>
#include <utility>

namespace Pbox::Ui
{
namespace
{
// Qt's event queue already orders the hand-off between threads, but it does so
// inside the Qt core library, where ThreadSanitizer cannot see it. The atomic
// makes the same ordering visible, so sanitizer runs only report real races.
struct Envelope
{
    std::move_only_function<void()> task;
    std::atomic_bool sealed{false};
};
} // namespace

GuiDispatcher::GuiDispatcher(QObject *context)
    : context_{context}
{}

void GuiDispatcher::post(std::move_only_function<void()> task) const
{
    // A context that is already gone takes nothing. The view models also require their senders to end first.
    // Read once and before the seal, so the receiving thread may free this dispatcher as soon as the task ran.
    QObject *const context = context_.data();
    if (context == nullptr)
    {
        return;
    }
    auto envelope = std::make_unique<Envelope>();
    envelope->task = std::move(task);
    envelope->sealed.store(true, std::memory_order_release);
    // Qt drops queued calls whose context object has been deleted.
    QMetaObject::invokeMethod(
        context,
        [envelope = std::move(envelope)] {
            if (envelope->sealed.load(std::memory_order_acquire))
            {
                envelope->task();
            }
        },
        Qt::QueuedConnection);
}
} // namespace Pbox::Ui
