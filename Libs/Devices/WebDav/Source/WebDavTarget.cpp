// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/WebDav/WebDavTarget.hpp"
#include <atomic>
#include <cstdio>
#include <exception>
#include <format>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/core/detail/base64.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <exec/asio/asio_thread_pool.hpp>
#include <exec/asio/use_sender.hpp>
#include <exec/async_scope.hpp>
#include <exec/task.hpp>
#include <openssl/ssl.h>
#include "Pbox/Devices/WebDav/DavPath.hpp"

namespace Pbox
{
namespace
{
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using exec::asio::use_sender;

// HTTP Basic sends "user:password" in base64. Beast's encoder is header-only and has not changed in years.
std::string basicAuth(const std::string &user, const std::string &password)
{
    const auto credentials = std::format("{}:{}", user, password);
    std::string encoded(beast::detail::base64::encoded_size(credentials.size()), '\0');
    encoded.resize(beast::detail::base64::encode(encoded.data(), credentials.data(), credentials.size()));
    return "Basic " + encoded;
}

http::verb mkcol()
{
    return http::string_to_verb("MKCOL");
}

struct ForwardStop
{
    stdexec::inplace_stop_source *target;
    void operator()() const noexcept
    {
        target->request_stop();
    }
};

// A stop may come from any thread, so the cancel is posted to the resolver's own thread.
struct ForwardCancel
{
    asio::thread_pool::executor_type executor;
    asio::ip::tcp::resolver *resolver;
    void operator()() const noexcept
    {
        asio::post(executor, [resolver = resolver] { resolver->cancel(); });
    }
};
} // namespace

struct WebDavTarget::Impl
{
    explicit Impl(WebDavOptions target_options)
        : options{std::move(target_options)}
        , address{parseDavUrl(options.url)}
        , authorization{basicAuth(options.user, options.password)}
    {
        tls.set_verify_mode(asio::ssl::verify_peer);
        if (options.ca_file.has_value())
        {
            boost::system::error_code error;
            tls.load_verify_file(options.ca_file->string(), error);
            if (error)
            {
                throw std::invalid_argument{std::format(
                    "The certificate file {} cannot be read: {}", options.ca_file->string(), error.message())};
            }
        }
        else
        {
            tls.set_default_verify_paths();
        }
    }

    exec::task<void> send(Upload upload);
    exec::task<void> connectAndSend(const Upload &upload, const std::string &event_folder);
    exec::task<asio::ip::tcp::resolver::results_type> resolve();
    template <class Stream>
    exec::task<void> exchange(Stream &stream, const Upload &upload, const std::string &event_folder);
    template <class Stream, class Request>
    exec::task<http::response<http::string_body>> roundTrip(Stream &stream, Request &request);

    WebDavOptions options;
    DavAddress address;
    std::string authorization;
    asio::ssl::context tls{asio::ssl::context::tls_client};
    exec::asio::asio_thread_pool pool{1};
    // Only touched on the pool's one thread.
    std::set<std::string> created_folders;
    std::atomic_bool shut_down{false};
    // Stops the uploads that are running, because the scope's own stop does not reach them.
    stdexec::inplace_stop_source shutdown_source;
    exec::async_scope scope;
};

template <class Stream, class Request>
exec::task<http::response<http::string_body>> WebDavTarget::Impl::roundTrip(Stream &stream, Request &request)
{
    beast::get_lowest_layer(stream).expires_after(options.timeout);
    co_await http::async_write(stream, request, use_sender);
    beast::flat_buffer buffer;
    http::response<http::string_body> response;
    beast::get_lowest_layer(stream).expires_after(options.timeout);
    co_await http::async_read(stream, buffer, response, use_sender);
    co_return response;
}

template <class Stream>
exec::task<void> WebDavTarget::Impl::exchange(Stream &stream, const Upload &upload, const std::string &event_folder)
{
    const auto host = std::format("{}:{}", address.host, address.port);
    if (not created_folders.contains(event_folder))
    {
        const auto folder_path = davPath(address, event_folder);
        http::request<http::empty_body> request{mkcol(), folder_path, 11};
        request.set(http::field::host, host);
        request.set(http::field::authorization, authorization);
        const auto response = co_await roundTrip(stream, request);
        const auto status = response.result_int();
        if (status == 401)
        {
            throw std::runtime_error{"The WebDAV server refused the user or the password"};
        }
        if (status == 409)
        {
            throw std::runtime_error{std::format("The folder in the WebDAV address does not exist: {}", options.url)};
        }
        // 405 means the folder is there already, which is just as good.
        if (status != 201 and status != 405)
        {
            throw std::runtime_error{std::format("The WebDAV server answered {} {} for MKCOL {}",
                                                 status,
                                                 std::string_view{response.reason()},
                                                 folder_path)};
        }
        created_folders.insert(event_folder);
    }

    const auto file_path = davPath(address, upload.remote_path);
    http::request<http::file_body> request{http::verb::put, file_path, 11};
    request.set(http::field::host, host);
    request.set(http::field::authorization, authorization);
    request.set(http::field::content_type, "image/jpeg");
    beast::error_code error;
    // The photo is streamed from the disk, so it is never held in memory as a whole.
    request.body().open(upload.file.c_str(), beast::file_mode::scan, error);
    if (error)
    {
        throw std::runtime_error{std::format("The photo {} cannot be read: {}", upload.file.string(), error.message())};
    }
    request.prepare_payload();
    const auto response = co_await roundTrip(stream, request);
    const auto status = response.result_int();
    if (status == 401)
    {
        throw std::runtime_error{"The WebDAV server refused the user or the password"};
    }
    if (status != 201 and status != 204)
    {
        throw std::runtime_error{std::format(
            "The WebDAV server answered {} {} for PUT {}", status, std::string_view{response.reason()}, file_path)};
    }
}

exec::task<asio::ip::tcp::resolver::results_type> WebDavTarget::Impl::resolve()
{
    auto executor = pool.get_executor();
    asio::ip::tcp::resolver resolver{executor};
    // A name lookup ignores asio cancellation, but resolver.cancel() ends it.
    // Both the timeout and a stop do that on the pool's own thread, because the
    // resolver must not be touched from another one.
    asio::steady_timer deadline{executor, options.timeout};
    deadline.async_wait([&resolver](const boost::system::error_code &error) {
        if (not error)
        {
            resolver.cancel();
        }
    });
    std::optional<stdexec::inplace_stop_callback<ForwardCancel>> on_stop;
    on_stop.emplace(co_await stdexec::read_env(stdexec::get_stop_token), ForwardCancel{executor, &resolver});
    std::exception_ptr error;
    asio::ip::tcp::resolver::results_type endpoints;
    try
    {
        endpoints = co_await (resolver.async_resolve(address.host, address.port, use_sender) |
                              stdexec::upon_stopped([] { return asio::ip::tcp::resolver::results_type{}; }));
    }
    catch (...)
    {
        error = std::current_exception();
    }
    const bool timed_out = deadline.expiry() <= asio::steady_timer::clock_type::now();
    // The stop callback goes first, so nothing can post a cancel after the last post below.
    on_stop.reset();
    deadline.cancel();
    // Handlers that still refer to the resolver run before it goes away, because the pool has one thread.
    co_await asio::post(executor, use_sender);
    if (error)
    {
        std::rethrow_exception(error);
    }
    if (endpoints.empty())
    {
        if (timed_out)
        {
            throw std::runtime_error{std::format("The name {} was not found in time", address.host)};
        }
        co_await stdexec::just_stopped();
    }
    co_return endpoints;
}

exec::task<void> WebDavTarget::Impl::connectAndSend(const Upload &upload, const std::string &event_folder)
{
    auto executor = pool.get_executor();
    const auto endpoints = co_await resolve();
    if (address.tls)
    {
        beast::ssl_stream<beast::tcp_stream> stream{executor, tls};
        // The server name lets a server with several sites pick the right certificate. TLS forbids it for addresses.
        boost::system::error_code not_an_address;
        asio::ip::make_address(address.host, not_an_address);
        if (not_an_address and not SSL_set_tlsext_host_name(stream.native_handle(), address.host.c_str()))
        {
            throw std::runtime_error{"The server name could not be set for TLS"};
        }
        stream.set_verify_callback(asio::ssl::host_name_verification{address.host});
        beast::get_lowest_layer(stream).expires_after(options.timeout);
        co_await beast::get_lowest_layer(stream).async_connect(endpoints, use_sender);
        beast::get_lowest_layer(stream).expires_after(options.timeout);
        co_await stream.async_handshake(asio::ssl::stream_base::client, use_sender);
        co_await exchange(stream, upload, event_folder);
    }
    else
    {
        beast::tcp_stream stream{executor};
        stream.expires_after(options.timeout);
        co_await stream.async_connect(endpoints, use_sender);
        co_await exchange(stream, upload, event_folder);
    }
}

exec::task<void> WebDavTarget::Impl::send(Upload upload)
{
    const auto event_folder = std::filesystem::path{upload.remote_path}.parent_path().generic_string();
    // The upload stops when its caller stops it, and when the target shuts down.
    stdexec::inplace_stop_source stop;
    const stdexec::inplace_stop_callback<ForwardStop> caller_stopped{
        co_await stdexec::read_env(stdexec::get_stop_token), ForwardStop{&stop}};
    const stdexec::inplace_stop_callback<ForwardStop> shutting_down{shutdown_source.get_token(), ForwardStop{&stop}};
    std::exception_ptr error;
    bool finished{false};
    try
    {
        // A stopped upload is turned into a flag here, so its sockets and the
        // open photo are closed on the pool's thread before the caller hears of it.
        finished = co_await (stdexec::write_env(connectAndSend(upload, event_folder),
                                                stdexec::prop{stdexec::get_stop_token, stop.get_token()}) |
                             stdexec::then([] { return true; }) | stdexec::upon_stopped([] { return false; }));
    }
    catch (const std::exception &failure)
    {
        error = std::make_exception_ptr(std::runtime_error{
            std::format("Uploading to {}:{} failed: {}", address.host, address.port, failure.what())});
    }
    if (error)
    {
        std::rethrow_exception(error);
    }
    if (not finished)
    {
        co_await stdexec::just_stopped();
    }
}

WebDavTarget::WebDavTarget(WebDavOptions options)
    : impl_{std::make_unique<Impl>(std::move(options))}
{}

WebDavTarget::~WebDavTarget()
{
    if (not impl_->shut_down)
    {
        std::fputs("WebDavTarget destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

UploadSender WebDavTarget::upload(Upload upload)
{
    // The scope tracks the upload, so shutdown waits for it. Its nest hands
    // the work the scope's own stop token, so the caller's token is passed on
    // explicitly, and a stop from the caller cancels the running step.
    return stdexec::read_env(stdexec::get_stop_token) |
           stdexec::let_value([this, upload = std::move(upload)](stdexec::inplace_stop_token caller) mutable {
               return impl_->scope.nest(
                   stdexec::write_env(stdexec::starts_on(impl_->pool.get_scheduler(), impl_->send(std::move(upload))),
                                      stdexec::prop{stdexec::get_stop_token, caller}));
           });
}

ShutdownSender WebDavTarget::shutdown()
{
    impl_->shutdown_source.request_stop();
    impl_->scope.request_stop();
    // A shutdown must always finish, so it ignores the caller's stop.
    return stdexec::write_env(impl_->scope.on_empty() | stdexec::then([this]() noexcept { impl_->shut_down = true; }),
                              stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}});
}
} // namespace Pbox
