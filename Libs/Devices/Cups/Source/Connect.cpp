// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Connect.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <format>
#include <stdexcept>
#include <utility>
#include <boost/url/parse.hpp>
#include <boost/url/url.hpp>

namespace Pbox::Cups
{
std::string lastCupsError()
{
    const char *reason = cupsLastErrorString();
    return reason != nullptr ? reason : "no reason given";
}

namespace
{
// An address may carry a user and a password, which must not reach the log or the admin.
std::string withoutUserInfo(std::string_view destination)
{
    auto parsed = boost::urls::parse_uri(destination);
    if (not parsed)
    {
        return std::string{destination};
    }
    boost::urls::url address{*parsed};
    address.remove_userinfo();
    return std::string{address.buffer()};
}
} // namespace

std::string reasonFor(std::string_view destination, std::string_view step)
{
    return std::format("The printer '{}' {}: {}", withoutUserInfo(destination), step, lastCupsError());
}

[[noreturn]] void fail(std::string_view destination, std::string_view step)
{
    throw std::runtime_error{reasonFor(destination, step)};
}

/// What libcups asks while it waits on a printer. It asks again after every tick, so a stop is seen within one.
struct Connection::Wait
{
    static constexpr std::chrono::milliseconds kTick{1000};

    Wait(std::chrono::milliseconds timeout, std::stop_token stop_token)
        : tick{std::clamp(timeout, std::chrono::milliseconds{1}, kTick)}
        , ticks_left{static_cast<int>((timeout + tick - std::chrono::milliseconds{1}) / tick)}
        , stop{std::move(stop_token)}
        , on_stop{stop, CancelOnStop{&cancel}}
    {}
    Wait(const Wait &) = delete;
    Wait &operator=(const Wait &) = delete;
    Wait(Wait &&) = delete;
    Wait &operator=(Wait &&) = delete;
    ~Wait() = default;

    static int keepWaiting(http_t * /*http*/, void *data) noexcept
    {
        auto &wait = *static_cast<Wait *>(data);
        return not wait.stop.stop_requested() and --wait.ticks_left > 0 ? 1 : 0;
    }

    std::chrono::milliseconds tick;
    int ticks_left;
    std::stop_token stop;
    // Before on_stop, which points at it.
    int cancel{0};
    std::stop_callback<CancelOnStop> on_stop;
};

std::expected<Connection, std::string> Connection::open(const std::string &destination,
                                                        std::chrono::milliseconds timeout,
                                                        std::stop_token stop)
{
    auto wait = std::make_unique<Wait>(timeout, std::move(stop));
    const bool address = isAddress(destination);
    Dest dest{address ? cupsGetDestWithURI(nullptr, destination.c_str())
                      : cupsGetNamedDest(CUPS_HTTP_DEFAULT, destination.c_str(), nullptr)};
    if (not dest)
    {
        return std::unexpected(reasonFor(destination, address ? "is not a valid address" : "is not set up in CUPS"));
    }
    // An address is reached directly. A queue is reached through the CUPS scheduler.
    const auto flags = address ? CUPS_DEST_FLAGS_DEVICE : CUPS_DEST_FLAGS_NONE;
    std::array<char, 1024> resource{};
    Http http{cupsConnectDest(dest.get(),
                              flags,
                              static_cast<int>(timeout.count()),
                              &wait->cancel,
                              resource.data(),
                              resource.size(),
                              nullptr,
                              nullptr)};
    // libcups hands back a connection even when connecting failed, and would
    // then reconnect on its own for up to 30 s without the cancel flag.
    if (not http or httpGetFd(http.get()) < 0)
    {
        return std::unexpected(reasonFor(destination, "cannot be reached"));
    }
    httpSetTimeout(http.get(), std::chrono::duration<double>{wait->tick}.count(), &Wait::keepWaiting, wait.get());
    return Connection{std::move(wait), std::move(dest), std::move(http), resource.data()};
}

Connection::Connection(std::unique_ptr<Wait> wait, Dest dest, Http http, std::string resource)
    : wait_{std::move(wait)}
    , dest_{std::move(dest)}
    , http_{std::move(http)}
    , resource_{std::move(resource)}
{}

Connection::Connection(Connection &&) noexcept = default;
Connection::~Connection() = default;

http_t *Connection::http() const noexcept
{
    return http_.get();
}

cups_dest_t *Connection::dest() const noexcept
{
    return dest_.get();
}

const std::string &Connection::resource() const noexcept
{
    return resource_;
}

bool Connection::stopped() const noexcept
{
    return wait_ != nullptr and wait_->stop.stop_requested();
}
} // namespace Pbox::Cups
