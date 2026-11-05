// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <exception>
#include <string>

namespace Pbox
{
/**
 * The message of an exception, for the log.
 *
 * Anything that is no std::exception is called "unknown error", because it carries no message.
 */
inline std::string describe(const std::exception_ptr &error)
{
    try
    {
        std::rethrow_exception(error);
    }
    catch (const std::exception &exception)
    {
        return exception.what();
    }
    catch (...)
    {
        return "unknown error";
    }
}
} // namespace Pbox
