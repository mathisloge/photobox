// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <exception>
#include <string>

namespace Pbox
{
/**
 * Says in a few words why a network operation failed, for the log.
 *
 * Boost's own errors also name the line of Boost that raised them. Only
 * their message is kept, such as "Connection refused".
 */
std::string describeFailure(const std::exception &failure);

/**
 * Says why a stored failure happened, the same way as for the failure itself.
 *
 * A stored failure that is no std::exception reads as "unknown error".
 */
std::string describeFailure(const std::exception_ptr &failure);
} // namespace Pbox
