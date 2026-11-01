// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EspHomeClient.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <exception>
#include <format>
#include <stdexcept>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Net/Failure.hpp>
#include <Pbox/Net/Resolve.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <exec/asio/use_sender.hpp>

DEFINE_LOGGER(esphome);

namespace Pbox
{
namespace
{
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using exec::asio::use_sender;

std::string describe(const std::exception_ptr &error)
{
    try
    {
        std::rethrow_exception(error);
    }
    catch (const std::exception &exception)
    {
        return describeFailure(exception);
    }
    catch (...)
    {
        return "unknown error";
    }
}

HttpAddress plainHttp(const std::string &url)
{
    auto address = parseHttpUrl(url);
    if (address.tls)
    {
        throw std::invalid_argument{std::format("ESPHome's web server only speaks http, not {}", url)};
    }
    return address;
}
} // namespace

EspHomeClient::EspHomeClient(EspHomeOptions options, Events events)
    : options_{std::move(options)}
    , address_{plainHttp(options_.url)}
    , events_{std::move(events)}
{}

EspHomeClient::~EspHomeClient()
{
    if (not shut_down_)
    {
        std::fputs("EspHomeClient destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

void EspHomeClient::start()
{
    scope_.spawn(stdexec::starts_on(pool_.get_scheduler(), follow()) |
                 stdexec::upon_error([this](std::exception_ptr error) noexcept {
                     LOG_ERROR(
                         logger_esphome(), "Following {} stopped unexpectedly: {}", options_.url, describe(error));
                 }));
}

void EspHomeClient::post(std::string path)
{
    // The hop to the client's thread belongs to the scope as well, so shutdown waits for it.
    scope_.spawn(stdexec::schedule(pool_.get_scheduler()) |
                 stdexec::then([this, path = std::move(path)]() mutable { queue(std::move(path)); }) |
                 stdexec::upon_error([this](std::exception_ptr error) noexcept {
                     LOG_ERROR(logger_esphome(), "A command to {} was lost: {}", options_.url, describe(error));
                 }));
}

void EspHomeClient::queue(std::string path)
{
    LOG_TRACE_L1(logger_esphome(), "{}: queued {}, a send is {}running", options_.url, path, sending_ ? "" : "not ");
    waiting_ = std::move(path);
    if (not std::exchange(sending_, true))
    {
        try
        {
            scope_.spawn(stdexec::starts_on(pool_.get_scheduler(), sendCommands()) |
                         stdexec::upon_error([this](std::exception_ptr) noexcept { sending_ = false; }) |
                         stdexec::upon_stopped([this]() noexcept { sending_ = false; }));
        }
        catch (...)
        {
            // Otherwise every later command would wait for a loop that never started.
            sending_ = false;
            throw;
        }
    }
}

void EspHomeClient::setHealthObserver(HealthObserver observer)
{
    const std::scoped_lock lock{health_mutex_};
    observer_ = std::move(observer);
    if (observer_)
    {
        observer_(health_);
    }
}

ShutdownSender EspHomeClient::shutdown()
{
    scope_.request_stop();
    // A shutdown must always finish, so it ignores the caller's stop.
    return stdexec::write_env(scope_.on_empty() | stdexec::then([this]() noexcept { shut_down_ = true; }),
                              stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}});
}

void EspHomeClient::report(DeviceHealth health, const std::string &reason)
{
    const std::scoped_lock lock{health_mutex_};
    if (std::exchange(health_, health) == health)
    {
        return;
    }
    if (health == DeviceHealth::Ok)
    {
        LOG_INFO(logger_esphome(), "The ESPHome device {} is connected", options_.url);
    }
    else
    {
        LOG_WARNING(logger_esphome(), "The ESPHome device {} cannot be reached: {}", options_.url, reason);
    }
    if (not observer_)
    {
        return;
    }
    // A failing observer must not end the following of the device.
    try
    {
        observer_(health);
    }
    catch (const std::exception &error)
    {
        LOG_ERROR(logger_esphome(), "The health observer of {} failed: {}", options_.url, error.what());
    }
    catch (...)
    {
        LOG_ERROR(logger_esphome(), "The health observer of {} failed", options_.url);
    }
}

exec::task<void> EspHomeClient::follow()
{
    auto wait = options_.first_retry;
    asio::steady_timer pause{pool_.get_executor()};
    while (true)
    {
        bool opened{false};
        std::string reason;
        try
        {
            co_await streamOnce(opened);
            reason = "the event stream ended";
        }
        catch (const std::exception &error)
        {
            reason = describeFailure(error);
        }
        reached_.reset();
        // A device that comes back may show anything, so it gets the wanted command again.
        sent_.reset();
        LOG_TRACE_L1(logger_esphome(), "{}: the stream ended: {}", options_.url, reason);
        report(DeviceHealth::Error, reason);
        // A stream that was open shows the device is fine, so the next try comes soon.
        if (opened)
        {
            wait = options_.first_retry;
        }
        pause.expires_after(wait);
        co_await pause.async_wait(use_sender);
        wait = std::min(wait * 2, options_.max_retry);
    }
}

exec::task<void> EspHomeClient::streamOnce(bool &opened)
{
    auto executor = pool_.get_executor();
    const auto endpoints =
        co_await resolveHost(executor, scope_, address_.host, address_.port, options_.request_timeout);
    beast::tcp_stream stream{executor};
    stream.expires_after(options_.request_timeout);
    const auto reached = co_await stream.async_connect(endpoints, use_sender);

    http::request<http::empty_body> request{http::verb::get, address_.base_path + "/events", 11};
    request.set(http::field::host, std::format("{}:{}", address_.host, address_.port));
    request.set(http::field::accept, "text/event-stream");
    request.set(http::field::cache_control, "no-cache");
    stream.expires_after(options_.request_timeout);
    co_await http::async_write(stream, request, use_sender);

    beast::flat_buffer buffer;
    http::response_parser<http::buffer_body> parser;
    parser.body_limit(boost::none);
    stream.expires_after(options_.request_timeout);
    co_await http::async_read_header(stream, buffer, parser, use_sender);
    if (parser.get().result() != http::status::ok)
    {
        throw std::runtime_error{std::format("the device answered {} for its event stream", parser.get().result_int())};
    }
    opened = true;
    LOG_TRACE_L1(logger_esphome(), "{}: the stream is open", options_.url);
    // Commands go there too, so they never need a name lookup of their own.
    reached_ = reached;
    report(DeviceHealth::Ok, {});
    if (events_.connected)
    {
        events_.connected();
    }

    // Everything one socket read brought is parsed at once, even when it spans many chunks.
    // Reading the header turned this off, so it is set only now.
    parser.eager(true);
    EventStreamParser events;
    // Smaller than one socket read, so a busy stream fills it often and a full piece is an everyday case.
    std::array<char, 256> chunk{};
    std::size_t malformed_seen{0};
    while (not parser.is_done())
    {
        parser.get().body().data = chunk.data();
        parser.get().body().size = chunk.size();
        // The device pings regularly, so silence this long means the stream is dead.
        stream.expires_after(options_.stall_timeout);
        try
        {
            co_await http::async_read_some(stream, buffer, parser, use_sender);
        }
        catch (const boost::system::system_error &error)
        {
            // A full piece is no error, it only means more is waiting.
            if (error.code() != http::error::need_buffer)
            {
                throw;
            }
        }
        events.feed({chunk.data(), chunk.size() - parser.get().body().size});
        for (const auto &event : events.take())
        {
            if (events_.state)
            {
                events_.state(event);
            }
        }
        // One log line per connection is enough to notice a device that sends nonsense.
        if (events.malformed() > 0 and malformed_seen == 0)
        {
            LOG_WARNING(logger_esphome(), "The ESPHome device {} sent an event that could not be read", options_.url);
        }
        malformed_seen = events.malformed();
    }
}

exec::task<void> EspHomeClient::sendCommands()
{
    while (auto path = std::exchange(waiting_, std::nullopt))
    {
        if (path == sent_)
        {
            LOG_TRACE_L1(logger_esphome(), "{}: skipped {}, the device already has it", options_.url, *path);
            continue;
        }
        try
        {
            co_await command(std::move(*path));
        }
        catch (const std::exception &error)
        {
            // The next change of state sends a fresh command, so a failed one is only logged.
            LOG_WARNING(logger_esphome(), "A command to {} failed: {}", options_.url, describeFailure(error));
        }
    }
    sending_ = false;
}

exec::task<void> EspHomeClient::command(std::string path)
{
    // Only a device with an open stream takes commands. It gets the wanted effect again once it connects.
    if (not reached_.has_value())
    {
        LOG_TRACE_L1(logger_esphome(), "{}: dropped {} while no stream is open", options_.url, path);
        co_return;
    }
    LOG_TRACE_L1(logger_esphome(), "{}: sending {}", options_.url, path);
    beast::tcp_stream stream{pool_.get_executor()};
    stream.expires_after(options_.request_timeout);
    co_await stream.async_connect(*reached_, use_sender);
    http::request<http::empty_body> request{http::verb::post, address_.base_path + path, 11};
    request.set(http::field::host, std::format("{}:{}", address_.host, address_.port));
    request.prepare_payload();
    stream.expires_after(options_.request_timeout);
    co_await http::async_write(stream, request, use_sender);
    beast::flat_buffer buffer;
    http::response<http::string_body> response;
    stream.expires_after(options_.request_timeout);
    co_await http::async_read(stream, buffer, response, use_sender);
    if (response.result_int() < 200 or response.result_int() >= 300)
    {
        throw std::runtime_error{std::format("the device answered {} for {}", response.result_int(), path)};
    }
    // Only a command the device took counts, so one that failed is sent again when it is asked for.
    sent_ = std::move(path);
}
} // namespace Pbox
