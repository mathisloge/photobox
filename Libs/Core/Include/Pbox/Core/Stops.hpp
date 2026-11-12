// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file
 * The stop helpers that C++26 has no name for.
 */

#pragma once
#include <utility>
#include <stdexec/execution.hpp>

namespace Pbox
{
/**
 * Passes a stop request on to another stop source, as the callback of a stop token.
 */
struct ForwardStop
{
    /** The source that receives the stop. */
    stdexec::inplace_stop_source *target;

    void operator()() const noexcept
    {
        target->request_stop();
    }
};

/**
 * Completes with true once a sender without a value is done, and with false where it was stopped.
 * A failure passes through.
 */
template <stdexec::sender Sender>
auto completed(Sender &&sender)
{
    return std::forward<Sender>(sender) | stdexec::then([]() noexcept { return true; }) |
           stdexec::upon_stopped([]() noexcept { return false; });
}
} // namespace Pbox
