// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QPointer>
#include <concepts>
#include <cstdint>
#include <exception>
#include <functional>
#include <utility>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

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

/// How a sender ended without a value.
enum class Ended : std::uint8_t
{
    /// It failed, for example because a file could not be read.
    Failed,
    /// It was stopped, which only happens while the box shuts down.
    Stopped,
};

/**
 * Runs a sender in the scope and hands its outcome to the dispatcher's thread.
 *
 * The value, if the sender has one, goes to on_value, a failure or a stop to on_ended. Both run on
 * the Qt object's thread, and not at all once the object is gone. The
 * handlers are noexcept towards the sender, so running out of memory while
 * handing over ends the program, as it does everywhere else in the box.
 */
template <class Sender, class OnValue, class OnEnded>
void spawnOnGui(
    exec::async_scope &scope, const GuiDispatcher &dispatcher, Sender &&sender, OnValue on_value, OnEnded on_ended)
{
    // A failure and a stop each post their own copy of on_ended.
    static_assert(std::copy_constructible<OnEnded>, "on_ended is copied for the failure and for the stop");
    scope.spawn(std::forward<Sender>(sender) |
                stdexec::then([dispatcher, on_value = std::move(on_value)](auto... value) mutable noexcept {
                    dispatcher.post([on_value = std::move(on_value), ... value = std::move(value)]() mutable {
                        on_value(std::move(value)...);
                    });
                }) |
                stdexec::upon_error([dispatcher, on_ended](std::exception_ptr) noexcept {
                    dispatcher.post([on_ended] { on_ended(Ended::Failed); });
                }) |
                stdexec::upon_stopped(
                    [dispatcher, on_ended]() noexcept { dispatcher.post([on_ended] { on_ended(Ended::Stopped); }); }));
}
} // namespace Pbox::Ui
