// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/WebDav/WebDavTarget.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>
#include <Pbox/Core/Stops.hpp>
#include <Pbox/Net/Failure.hpp>
#include <Pbox/Net/Resolve.hpp>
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
#include <openssl/ssl.h>
#include <stdexec/execution.hpp>
#include "Pbox/Devices/WebDav/DavPath.hpp"

namespace Pbox
{
namespace
{
namespace asio = boost::asio;
namespace beast = boost::beast;

/// Only JPEGs are announced as images, every other file such as a RAW goes up as plain bytes.
std::string_view contentTypeFor(const std::filesystem::path &file)
{
    auto extension = file.extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return std::tolower(c); });
    return extension == ".jpg" or extension == ".jpeg" ? "image/jpeg" : "application/octet-stream";
}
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

// With a large send buffer a write is done long before the photo left the
// box, and the wait for the answer then covers the rest of a slow upload. A
// small one keeps the progress timeout honest. The photo goes out in small
// pieces, which Nagle's algorithm would hold back until each one is
// acknowledged, so it is switched off.
void limitSendBuffer(asio::ip::tcp::socket &socket)
{
    boost::system::error_code ignored;
    socket.set_option(asio::socket_base::send_buffer_size{64 * 1024}, ignored);
    socket.set_option(asio::ip::tcp::no_delay{true}, ignored);
}

} // namespace

struct WebDavTarget::Impl
{
    explicit Impl(WebDavOptions target_options)
        : options{std::move(target_options)}
        , address{parseHttpUrl(options.url)}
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

    stdexec::task<void> send(Upload upload);
    stdexec::task<void> connectAndSend(const Upload &upload, const std::string &event_folder);
    template <class Stream>
    stdexec::task<void> exchange(Stream &stream, const Upload &upload, const std::string &event_folder);
    template <class Stream, class Request>
    stdexec::task<http::response<http::string_body>> roundTrip(Stream &stream, Request &request);

    WebDavOptions options;
    HttpAddress address;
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
stdexec::task<http::response<http::string_body>> WebDavTarget::Impl::roundTrip(Stream &stream, Request &request)
{
    // The timeout starts over with every piece that goes out, so a slow line
    // that keeps moving finishes a large photo, and one that stalls still fails.
    http::serializer<true, typename Request::body_type, typename Request::fields_type> serializer{request};
    while (not serializer.is_done())
    {
        beast::get_lowest_layer(stream).expires_after(options.timeout);
        co_await http::async_write_some(stream, serializer, use_sender);
    }
    beast::flat_buffer buffer;
    http::response<http::string_body> response;
    beast::get_lowest_layer(stream).expires_after(options.timeout);
    co_await http::async_read(stream, buffer, response, use_sender);
    co_return response;
}

template <class Stream>
stdexec::task<void> WebDavTarget::Impl::exchange(Stream &stream, const Upload &upload, const std::string &event_folder)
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
    request.set(http::field::content_type, contentTypeFor(upload.file));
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

stdexec::task<void> WebDavTarget::Impl::connectAndSend(const Upload &upload, const std::string &event_folder)
{
    auto executor = pool.get_executor();
    const auto endpoints =
        co_await resolveHost(pool.get_executor(), scope, address.host, address.port, options.timeout);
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
        limitSendBuffer(beast::get_lowest_layer(stream).socket());
        beast::get_lowest_layer(stream).expires_after(options.timeout);
        co_await stream.async_handshake(asio::ssl::stream_base::client, use_sender);
        co_await exchange(stream, upload, event_folder);
    }
    else
    {
        beast::tcp_stream stream{executor};
        stream.expires_after(options.timeout);
        co_await stream.async_connect(endpoints, use_sender);
        limitSendBuffer(stream.socket());
        co_await exchange(stream, upload, event_folder);
    }
}

stdexec::task<void> WebDavTarget::Impl::send(Upload upload)
{
    const auto event_folder = std::filesystem::path{upload.remote_path}.parent_path().generic_string();
    const auto caller = co_await stdexec::read_env(stdexec::get_stop_token);
    // The upload stops when its caller stops it, and when the target shuts down.
    // The stop source and its callbacks end with the frame. A task destroys its
    // frame before it reports a value, an error or a stop ([task.promise]/3, /5, /8).
    stdexec::inplace_stop_source stop;
    const stdexec::inplace_stop_callback<ForwardStop> caller_stopped{caller, ForwardStop{&stop}};
    const stdexec::inplace_stop_callback<ForwardStop> shutting_down{shutdown_source.get_token(), ForwardStop{&stop}};
    try
    {
        // A stop goes on to the caller as it is. The sockets live in
        // connectAndSend's frame and the open photo in the exchange it awaits.
        // Both end before the stop is reported.
        // Every co_await comes back to the start scheduler first, a stop included
        // ([task.promise]/6, [exec.affine]/5). upload() starts this task on the
        // pool, so they close on the pool's thread before the caller hears of it.
        co_await stdexec::write_env(connectAndSend(upload, event_folder),
                                    stdexec::prop{stdexec::get_stop_token, stop.get_token()});
    }
    catch (const std::exception &failure)
    {
        throw std::runtime_error{
            std::format("Uploading to {}:{} failed: {}", address.host, address.port, describeFailure(failure))};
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
    return stdexec::unstoppable(impl_->scope.on_empty() |
                                stdexec::then([this]() noexcept { impl_->shut_down = true; }));
}
} // namespace Pbox
