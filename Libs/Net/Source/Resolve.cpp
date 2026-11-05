// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Net/Resolve.hpp"
#include <exception>
#include <format>
#include <memory>
#include <stdexcept>
#include <utility>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/steady_timer.hpp>
#include <exec/asio/use_sender.hpp>

namespace Pbox
{
namespace
{
namespace asio = boost::asio;
using exec::asio::use_sender;

/**
 * The answer of one name lookup, and the wait for it.
 *
 * A lookup cannot be cancelled once it runs, so it is spawned into the
 * caller's scope, which owns it until it ends. The caller waits on a timer
 * instead, which the answer, a stop or the timeout ends. Everything here
 * happens on the executor's one thread.
 *
 * Asio runs the lookups of one I/O context one after another. A lookup nobody
 * waits for any more is cancelled, which drops it from that queue if it has
 * not started yet. So a name that never answers never piles up lookups.
 */
struct Lookup
{
    explicit Lookup(const asio::any_io_executor &executor)
        : wake{executor}
        , resolver{executor}
    {}

    void answer(std::vector<asio::ip::tcp::endpoint> found, std::exception_ptr failure) noexcept
    {
        done = true;
        endpoints = std::move(found);
        error = std::move(failure);
        wake.cancel();
    }

    asio::steady_timer wake;
    asio::ip::tcp::resolver resolver;
    bool done{false};
    std::exception_ptr error;
    std::vector<asio::ip::tcp::endpoint> endpoints;
};
} // namespace

stdexec::task<std::vector<asio::ip::tcp::endpoint>> resolveHost(asio::any_io_executor executor,
                                                                exec::async_scope &scope,
                                                                std::string host,
                                                                std::string port,
                                                                std::chrono::milliseconds timeout)
{
    boost::system::error_code not_an_address;
    const auto ip = asio::ip::make_address(host, not_an_address);
    if (not not_an_address)
    {
        co_return std::vector{asio::ip::tcp::endpoint{ip, static_cast<unsigned short>(std::stoi(port))}};
    }
    // Why shared: the lookup in the scope and this wait both hold it, and the
    // lookup may end after the caller stopped waiting.
    auto lookup = std::make_shared<Lookup>(executor);
    lookup->wake.expires_after(timeout);
    scope.spawn(lookup->resolver.async_resolve(host, port, use_sender) |
                stdexec::then([lookup](const asio::ip::tcp::resolver::results_type &found) {
                    lookup->answer({found.begin(), found.end()}, nullptr);
                }) |
                stdexec::upon_error([lookup](std::exception_ptr failure) noexcept { lookup->answer({}, failure); }) |
                stdexec::upon_stopped([lookup]() noexcept {
                    lookup->answer({}, std::make_exception_ptr(std::runtime_error{"the lookup was stopped"}));
                }));
    // The answer and a stop both end the wait early. Either way the wait itself just returns.
    co_await (lookup->wake.async_wait(use_sender) | stdexec::upon_stopped([] {}));
    if (lookup->done)
    {
        if (lookup->error)
        {
            try
            {
                std::rethrow_exception(lookup->error);
            }
            catch (const std::exception &failure)
            {
                throw std::runtime_error{std::format("The name {} was not found: {}", host, failure.what())};
            }
        }
        co_return std::move(lookup->endpoints);
    }
    // Nobody waits for the lookup any more, so it leaves the queue if it has not started yet.
    lookup->resolver.cancel();
    if ((co_await stdexec::read_env(stdexec::get_stop_token)).stop_requested())
    {
        co_await stdexec::just_stopped();
    }
    throw std::runtime_error{std::format("The name {} was not found in time", host)};
}
} // namespace Pbox
