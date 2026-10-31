// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>
#include "ManualExecutor.hpp"

namespace Pbox::Testing
{
/**
 * Runs the manual executor until the sender completes.
 *
 * This is the test counterpart of waiting for a sender on real threads. It
 * never advances virtual time, so a sender that waits for a timer counts as
 * stuck. A stuck sender is a broken test and terminates the run instead of
 * hanging it. Errors are rethrown, values are discarded.
 */
template <stdexec::sender Sender>
void drive(ManualExecutor &executor, Sender &&sender)
{
    exec::async_scope scope;
    bool done{false};
    std::exception_ptr error;
    scope.spawn(std::forward<Sender>(sender) | stdexec::then([&](auto &&...) noexcept { done = true; }) |
                stdexec::upon_error([&](auto failure) noexcept {
                    if constexpr (std::is_same_v<decltype(failure), std::exception_ptr>)
                    {
                        error = failure;
                    }
                    else
                    {
                        error = std::make_exception_ptr(std::runtime_error{"drive: the sender failed"});
                    }
                    done = true;
                }) |
                stdexec::upon_stopped([&]() noexcept { done = true; }));
    while (not done)
    {
        if (executor.runReady() == 0)
        {
            // The scope still holds the sender, so there is no clean way to
            // unwind from here.
            std::fputs("drive: the sender is stuck and nothing is left to run\n", stderr);
            std::terminate();
        }
    }
    if (error)
    {
        std::rethrow_exception(error);
    }
}
} // namespace Pbox::Testing
