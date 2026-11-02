// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/Download/DownloadServer.hpp"
#include <array>
#include <atomic>
#include <cstdio>
#include <exception>
#include <format>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Net/Failure.hpp>
#include <boost/asio/error.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <exec/asio/asio_thread_pool.hpp>
#include <exec/asio/use_sender.hpp>
#include <exec/async_scope.hpp>
#include <exec/task.hpp>
#include <openssl/rand.h>
#include "Pages.hpp"
#include "Routes.hpp"

DEFINE_LOGGER(download);

namespace Pbox
{
namespace
{
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using exec::asio::use_sender;
using tcp = asio::ip::tcp;
using Download::Answer;

std::string randomPageId()
{
    std::array<unsigned char, 16> bytes{};
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1)
    {
        throw std::runtime_error{"No random bytes for a page link"};
    }
    std::string id;
    id.reserve(bytes.size() * 2);
    for (const auto byte : bytes)
    {
        id += std::format("{:02x}", byte);
    }
    return id;
}

// Counts a connection for as long as its coroutine lives, also when a stop ends it.
struct Counted
{
    explicit Counted(std::size_t &count)
        : count{count}
    {}
    Counted(const Counted &) = delete;
    Counted &operator=(const Counted &) = delete;
    Counted(Counted &&) = delete;
    Counted &operator=(Counted &&) = delete;
    ~Counted()
    {
        --count;
    }

    std::size_t &count;
};
} // namespace

struct DownloadServer::Impl
{
    explicit Impl(DownloadServerOptions server_options)
        : options{std::move(server_options)}
        , pages{options.event_folder}
        , acceptor{pool.get_executor(), tcp::endpoint{asio::ip::address_v4::any(), options.port}}
        , port{acceptor.local_endpoint().port()}
    {}

    exec::task<void> acceptAll();
    exec::task<void> serve(tcp::socket socket);
    exec::task<void> respond(beast::tcp_stream &stream, const http::request<http::empty_body> &request);
    std::optional<std::string> pageFor(const std::string &id) const;
    template <class Body>
    exec::task<void> send(beast::tcp_stream &stream, http::response<Body> &response, bool head);
    exec::task<void> sendText(beast::tcp_stream &stream,
                              const http::request<http::empty_body> &request,
                              http::status status,
                              std::string body);

    DownloadServerOptions options;
    exec::asio::asio_thread_pool pool{1};
    // Only touched on the server's thread once it runs.
    Download::Pages pages;
    tcp::acceptor acceptor;
    unsigned short port;
    std::size_t connections{0};
    std::atomic_bool shut_down{false};
    exec::async_scope scope;
};

exec::task<void> DownloadServer::Impl::acceptAll()
{
    asio::steady_timer pause{pool.get_executor()};
    // Only the first of a run of failures is logged, so a box out of file handles does not flood the log.
    bool failing{false};
    while (true)
    {
        std::optional<tcp::socket> socket;
        try
        {
            socket.emplace(co_await acceptor.async_accept(use_sender));
            failing = false;
        }
        catch (const boost::system::system_error &error)
        {
            // Asio already retries a phone that gave up while connecting, so only the box's own trouble gets here.
            if (not std::exchange(failing, true))
            {
                LOG_WARNING(logger_download(), "Phones cannot connect: {}", describeFailure(error));
            }
        }
        if (not socket.has_value())
        {
            // Out of file handles, for example. A short pause keeps that from spinning.
            pause.expires_after(std::chrono::milliseconds{100});
            co_await pause.async_wait(use_sender);
            continue;
        }
        if (connections >= options.max_connections)
        {
            boost::system::error_code ignored;
            const auto peer = socket->remote_endpoint(ignored);
            LOG_TRACE_L1(logger_download(),
                         "Turned away {} port {} with {} connected",
                         peer.address().to_string(),
                         peer.port(),
                         connections);
            socket->close(ignored);
            continue;
        }
        ++connections;
        scope.spawn(stdexec::starts_on(pool.get_scheduler(), serve(std::move(*socket))) |
                    stdexec::upon_error([](std::exception_ptr) noexcept {}));
    }
}

exec::task<void> DownloadServer::Impl::serve(tcp::socket socket)
{
    const Counted counted{connections};
    beast::tcp_stream stream{std::move(socket)};
    beast::flat_buffer buffer;
    bool first_request{true};
    try
    {
        while (true)
        {
            http::request_parser<http::empty_body> parser;
            parser.header_limit(8 * 1024);
            // The body is never read, so its size alone must not end the request before it gets its 413.
            parser.body_limit(boost::none);
            // A phone's first request gets the whole timeout. A kept connection only waits a little for its next.
            stream.expires_after(std::exchange(first_request, false) ? options.idle_timeout
                                                                     : options.keep_alive_timeout);
            co_await http::async_read_header(stream, buffer, parser, use_sender);
            const auto &request = parser.get();
            // A guest's phone only ever asks for pages and photos, so a body has no business here.
            if (parser.chunked() or parser.content_length().value_or(0) > 0)
            {
                http::response<http::string_body> refused{http::status::payload_too_large, request.version()};
                refused.keep_alive(false);
                refused.prepare_payload();
                co_await send(stream, refused, false);
                // The answer and its end go out before the close, so the phone reads the 413 even if the unread body
                // resets the connection.
                boost::system::error_code ignored;
                stream.socket().shutdown(tcp::socket::shutdown_send, ignored);
                co_return;
            }
            co_await respond(stream, request);
            if (not request.keep_alive())
            {
                boost::system::error_code ignored;
                stream.socket().shutdown(tcp::socket::shutdown_send, ignored);
                co_return;
            }
        }
    }
    catch (const std::exception &)
    {
        // A phone that leaves, stalls or sends nonsense is normal at an event, so it is not logged.
    }
}

std::optional<std::string> DownloadServer::Impl::pageFor(const std::string &id) const
{
    const auto listed = pages.photos(id);
    if (not listed.has_value())
    {
        return std::nullopt;
    }
    std::vector<Download::PagePhoto> photos;
    for (const auto &photo : *listed)
    {
        std::error_code missing;
        // A photo deleted by hand is left out, but the others keep their numbers.
        if (std::filesystem::is_regular_file(options.event_folder / photo.file, missing))
        {
            photos.push_back(photo);
        }
    }
    if (photos.empty())
    {
        return std::nullopt;
    }
    return Download::pageHtml(id, photos, options.texts);
}

exec::task<void> DownloadServer::Impl::respond(beast::tcp_stream &stream,
                                               const http::request<http::empty_body> &request)
{
    const auto answer = Download::route(request.method(), request.target());
    const bool head = request.method() == http::verb::head;
    switch (answer.kind)
    {
    case Answer::Kind::Page:
        if (auto html = pageFor(answer.page_id))
        {
            co_await sendText(stream, request, http::status::ok, std::move(*html));
            co_return;
        }
        break;
    case Answer::Kind::Photo: {
        const auto name = pages.photo(answer.page_id, answer.photo);
        if (not name.has_value())
        {
            break;
        }
        const std::filesystem::path file = *name;
        http::file_body::value_type body;
        boost::system::error_code missing;
        body.open((options.event_folder / file).c_str(), beast::file_mode::scan, missing);
        if (missing)
        {
            break;
        }
        http::response<http::file_body> response{std::piecewise_construct,
                                                 std::make_tuple(std::move(body)),
                                                 std::make_tuple(http::status::ok, request.version())};
        response.set(http::field::content_type, "image/jpeg");
        response.set(http::field::cache_control, "private, max-age=86400");
        if (answer.save)
        {
            response.set(http::field::content_disposition,
                         std::format("attachment; filename=\"{}\"", file.filename().string()));
        }
        response.keep_alive(request.keep_alive());
        response.prepare_payload();
        co_await send(stream, response, head);
        co_return;
    }
    case Answer::Kind::Redirect: {
        http::response<http::string_body> response{http::status::permanent_redirect, request.version()};
        response.set(http::field::location, std::format("/d/{}/", answer.page_id));
        response.keep_alive(request.keep_alive());
        response.prepare_payload();
        co_await send(stream, response, head);
        co_return;
    }
    case Answer::Kind::MethodNotAllowed: {
        http::response<http::string_body> response{http::status::method_not_allowed, request.version()};
        response.set(http::field::allow, "GET, HEAD");
        response.keep_alive(request.keep_alive());
        response.prepare_payload();
        co_await send(stream, response, false);
        co_return;
    }
    case Answer::Kind::NotFound:
        break;
    }
    co_await sendText(stream, request, http::status::not_found, Download::notFoundHtml(options.texts));
}

exec::task<void> DownloadServer::Impl::sendText(beast::tcp_stream &stream,
                                                const http::request<http::empty_body> &request,
                                                http::status status,
                                                std::string body)
{
    http::response<http::string_body> response{status, request.version()};
    response.set(http::field::content_type, "text/html; charset=utf-8");
    response.set(http::field::cache_control, "no-store");
    // The link holds the page's key, so it must never travel on to another site.
    response.set(http::field::referrer_policy, "no-referrer");
    response.set("X-Robots-Tag", "noindex");
    // The page has no scripts. These keep it that way, even if a name ever slipped through.
    response.set("X-Content-Type-Options", "nosniff");
    response.set("Content-Security-Policy", "default-src 'none'; img-src 'self'; style-src 'unsafe-inline'");
    response.keep_alive(request.keep_alive());
    response.body() = std::move(body);
    response.prepare_payload();
    co_await send(stream, response, request.method() == http::verb::head);
}

template <class Body>
exec::task<void> DownloadServer::Impl::send(beast::tcp_stream &stream, http::response<Body> &response, bool head)
{
    // Piece by piece, so the timeout means no progress for that long and a slow phone still gets a big photo.
    if (head)
    {
        http::response<http::empty_body> header{http::response_header<>{response.base()}};
        http::serializer<false, http::empty_body> serializer{header};
        while (not serializer.is_done())
        {
            stream.expires_after(options.idle_timeout);
            co_await http::async_write_some(stream, serializer, use_sender);
        }
        co_return;
    }
    http::serializer<false, Body> serializer{response};
    while (not serializer.is_done())
    {
        stream.expires_after(options.idle_timeout);
        co_await http::async_write_some(stream, serializer, use_sender);
    }
}

std::unique_ptr<DownloadServer::Impl> DownloadServer::listen(DownloadServerOptions options)
{
    const auto port = options.port;
    try
    {
        return std::make_unique<DownloadServer::Impl>(std::move(options));
    }
    catch (const boost::system::system_error &error)
    {
        // Callers see the standard type, so no Boost type leaks out of this library.
        throw std::system_error{std::error_code{error.code()},
                                std::format("Phone download cannot listen on port {}", port)};
    }
}

DownloadServer::DownloadServer(DownloadServerOptions options)
    : impl_{listen(std::move(options))}
{
    impl_->scope.spawn(stdexec::starts_on(impl_->pool.get_scheduler(), impl_->acceptAll()) |
                       stdexec::upon_error([](std::exception_ptr) noexcept {
                           LOG_ERROR(logger_download(), "Phone download stopped serving unexpectedly");
                       }));
    LOG_INFO(logger_download(), "Phone download at {}, listening on port {}", impl_->options.address, impl_->port);
}

DownloadServer::~DownloadServer()
{
    if (not impl_->shut_down)
    {
        std::fputs("DownloadServer destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

SharePage DownloadServer::newPage()
{
    auto id = randomPageId();
    auto url = std::format("{}/d/{}/", impl_->options.address, id);
    return {.id = std::move(id), .url = std::move(url)};
}

void DownloadServer::add(const std::string &page_id, std::string file)
{
    // The hop to the server's thread belongs to the scope, so shutdown waits for it.
    // It ignores the stop, because a photo shared just before the box quits must still be remembered.
    impl_->scope.spawn(
        stdexec::write_env(stdexec::schedule(impl_->pool.get_scheduler()) |
                               stdexec::then([impl = impl_.get(), page_id, file = std::move(file)]() mutable {
                                   if (not impl->pages.add(page_id, std::move(file)))
                                   {
                                       LOG_WARNING(logger_download(), "A file that is not a photo was not shared");
                                   }
                               }),
                           stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}}) |
        stdexec::upon_error(
            [](std::exception_ptr) noexcept { LOG_ERROR(logger_download(), "A photo could not be shared"); }));
}

ShutdownSender DownloadServer::shutdown()
{
    impl_->scope.request_stop();
    // A shutdown must always finish, so it ignores the caller's stop.
    return stdexec::write_env(impl_->scope.on_empty() |
                                  stdexec::then([impl = impl_.get()]() noexcept { impl->shut_down = true; }),
                              stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}});
}

unsigned short DownloadServer::port() const noexcept
{
    return impl_->port;
}
} // namespace Pbox
