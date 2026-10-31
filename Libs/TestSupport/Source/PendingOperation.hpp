// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <optional>
#include <utility>
#include <stdexec/execution.hpp>

namespace Pbox::Testing::Detail
{
/**
 * The stop handling every hand-driven test device shares.
 *
 * The operation waits in its device's queue until the test answers it. A stop
 * request takes it out of the queue and completes it with set_stopped.
 */
template <class Device, class Pending, class Receiver>
struct PendingOperation : Pending
{
    using operation_state_concept = stdexec::operation_state_t;
    using StopToken = stdexec::stop_token_of_t<stdexec::env_of_t<Receiver>>;

    struct OnStop
    {
        PendingOperation *self;
        void operator()() const noexcept
        {
            self->requestStop();
        }
    };

    PendingOperation(Device &device, Receiver receiver)
        : device{&device}
        , receiver{std::move(receiver)}
    {}

    Device *device;
    Receiver receiver;
    std::optional<stdexec::stop_callback_for_t<StopToken, OnStop>> on_stop;
    bool starting{false};
    bool stop_during_start{false};

    void start() & noexcept
    {
        auto token = stdexec::get_stop_token(stdexec::get_env(receiver));
        if (token.stop_requested())
        {
            stdexec::set_stopped(std::move(receiver));
            return;
        }
        device->enqueue(*this);
        // A stop that arrives while the callback is being registered must not
        // complete the operation inside emplace, so it is finished afterwards.
        starting = true;
        on_stop.emplace(std::move(token), OnStop{this});
        starting = false;
        if (stop_during_start)
        {
            on_stop.reset();
            stdexec::set_stopped(std::move(receiver));
        }
    }

    void requestStop() noexcept
    {
        if (not device->remove(*this))
        {
            return;
        }
        if (starting)
        {
            stop_during_start = true;
            return;
        }
        stdexec::set_stopped(std::move(receiver));
    }

    /// The stop callback goes first, so a late stop request cannot complete the operation twice.
    template <class Signal, class... Values>
    void finish(Signal signal, Values &&...values) noexcept
    {
        on_stop.reset();
        signal(std::move(receiver), std::forward<Values>(values)...);
    }
};
} // namespace Pbox::Testing::Detail
