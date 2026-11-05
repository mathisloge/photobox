// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <string>
#include <vector>
#include <boost/asio/any_io_executor.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

namespace Pbox
{
/**
 * Finds the addresses of a server name, or takes an address as it is.
 *
 * A name lookup cannot be cancelled once it runs. It is therefore spawned into
 * the given scope, which owns it until it ends, and the caller only waits for
 * the answer, a stop or the timeout. A late answer is dropped, and a lookup
 * that has not started yet when the wait ends is dropped too. Runs on the
 * executor's thread, which must be a single one.
 */
stdexec::task<std::vector<boost::asio::ip::tcp::endpoint>> resolveHost(boost::asio::any_io_executor executor,
                                                                       exec::async_scope &scope,
                                                                       std::string host,
                                                                       std::string port,
                                                                       std::chrono::milliseconds timeout);
} // namespace Pbox
