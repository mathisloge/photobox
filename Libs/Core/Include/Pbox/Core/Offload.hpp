// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <concepts>
#include <exception>
#include <expected>
#include <string>
#include <type_traits>
#include <utility>
#include <stdexec/execution.hpp>
#include "Describe.hpp"

namespace Pbox
{
/**
 * Runs a function on another scheduler and hands back its result, or why there is none.
 *
 * It completes with a std::expected that holds the function's value, or the
 * describe() text of what it threw. It never completes with an error, so the
 * code that awaits it checks one result instead of catching. That holds for a
 * scheduler whose schedule() cannot fail, like every one in this project. A
 * stop stays a stop, and then the function does not run.
 *
 * @code
 * auto decoded = co_await offload(workers, [&original] { return decode(original); });
 * if (not decoded.has_value())
 * {
 *     LOG_WARNING(logger(), "The photo could not be read: {}", decoded.error());
 * }
 * @endcode
 *
 * @param scheduler Where the function runs, such as the workers.
 * @param function What runs there. It must return a value, not void.
 */
template <stdexec::scheduler Scheduler, class Function>
    requires std::invocable<Function &> and (not std::is_void_v<std::invoke_result_t<Function &>>)
auto offload(Scheduler scheduler, Function function)
{
    using Result = std::expected<std::remove_cvref_t<std::invoke_result_t<Function &>>, std::string>;
    return stdexec::schedule(std::move(scheduler)) |
           stdexec::then([function = std::move(function)]() mutable noexcept -> Result {
               try
               {
                   return function();
               }
               catch (...)
               {
                   return std::unexpected(describe(std::current_exception()));
               }
           });
}
} // namespace Pbox
