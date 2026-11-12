// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file
 * The stop helpers that C++26 has no name for.
 */

#pragma once
#include <stdexec/execution.hpp>

namespace Pbox
{
/**
 * Passes a stop request on to another stop source, as the callback of a stop token.
 */
struct ForwardStop
{
    stdexec::inplace_stop_source *target;

    void operator()() const noexcept
    {
        target->request_stop();
    }
};
} // namespace Pbox
