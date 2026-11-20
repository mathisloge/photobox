// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>

namespace Pbox::Testing
{
struct DavRequest
{
    std::string method;
    std::string target;
    std::string authorization;
    std::string content_type;
    std::string body;
};

/**
 * A small WebDAV server for one test, over plain HTTP or TLS.
 *
 * It records every request and answers from a table per method. It can also
 * take connections and never answer, like a server that hangs.
 */
class FakeDav
{
  public:
    /// Any address in 127/8 works on Linux, which lets a test reach a certificate made for another name.
    explicit FakeDav(bool tls = false, std::string address = "127.0.0.1")
        : tls_{tls}
        , address_{std::move(address)}
        , acceptor_{io_, {boost::asio::ip::make_address(address_), 0}}
    {
        if (tls_)
        {
            const std::string folder = PHOTOBOX_TEST_CERTIFICATES;
            ssl_.use_certificate_chain_file(folder + "/localhost.pem");
            ssl_.use_private_key_file(folder + "/localhost-key.pem", boost::asio::ssl::context::pem);
        }
        answers_["MKCOL"] = 201;
        answers_["PUT"] = 201;
        boost::asio::co_spawn(io_, accept(), boost::asio::detached);
        thread_ = std::thread{[this] { io_.run(); }};
    }
    FakeDav(const FakeDav &) = delete;
    FakeDav &operator=(const FakeDav &) = delete;
    FakeDav(FakeDav &&) = delete;
    FakeDav &operator=(FakeDav &&) = delete;
    ~FakeDav()
    {
        io_.stop();
        thread_.join();
    }

    std::string url(std::string_view path) const
    {
        return std::format("{}://{}:{}{}", tls_ ? "https" : "http", address_, acceptor_.local_endpoint().port(), path);
    }

    void answer(const std::string &method, unsigned status)
    {
        const std::scoped_lock lock{mutex_};
        answers_[method] = status;
    }

    /// Reads request bodies in small pieces with a pause between them, like a slow line.
    void throttle(std::size_t piece, std::chrono::milliseconds pause)
    {
        const std::scoped_lock lock{mutex_};
        piece_ = piece;
        pause_ = pause;
    }

    /// Takes every connection and never answers.
    void hang()
    {
        const std::scoped_lock lock{mutex_};
        hang_ = true;
    }

    std::vector<DavRequest> requests() const
    {
        const std::scoped_lock lock{mutex_};
        return requests_;
    }

  private:
    boost::asio::awaitable<void> accept()
    {
        while (true)
        {
            auto socket = co_await acceptor_.async_accept(boost::asio::use_awaitable);
            boost::asio::co_spawn(io_, serve(std::move(socket)), boost::asio::detached);
        }
    }

    boost::asio::awaitable<void> serve(boost::asio::ip::tcp::socket socket)
    {
        // A modest receive buffer makes the client feel the slow reads soon. It
        // stays above a few loopback segments of 64 KiB, because TCP stalls on
        // window probes below that.
        if (piece_ != 0)
        {
            socket.set_option(boost::asio::socket_base::receive_buffer_size{256 * 1024});
        }
        if (tls_)
        {
            boost::beast::ssl_stream<boost::asio::ip::tcp::socket> stream{std::move(socket), ssl_};
            boost::system::error_code error;
            co_await stream.async_handshake(boost::asio::ssl::stream_base::server,
                                            boost::asio::redirect_error(boost::asio::use_awaitable, error));
            if (not error)
            {
                co_await talk(stream);
            }
        }
        else
        {
            co_await talk(socket);
        }
    }

    template <class Stream>
    boost::asio::awaitable<void> talk(Stream &stream)
    {
        namespace http = boost::beast::http;
        boost::beast::flat_buffer buffer;
        while (true)
        {
            http::request_parser<http::string_body> parser;
            parser.body_limit(64 * 1024 * 1024);
            boost::system::error_code error;
            std::size_t piece{0};
            std::chrono::milliseconds pause{0};
            {
                const std::scoped_lock lock{mutex_};
                piece = piece_;
                pause = pause_;
            }
            if (piece == 0)
            {
                co_await http::async_read(
                    stream, buffer, parser, boost::asio::redirect_error(boost::asio::use_awaitable, error));
            }
            else
            {
                boost::beast::flat_buffer small{piece};
                // Beast reads what the buffer can hold right now, so it gets its full size up front.
                small.reserve(piece);
                while (not error and not parser.is_done())
                {
                    co_await http::async_read_some(
                        stream, small, parser, boost::asio::redirect_error(boost::asio::use_awaitable, error));
                    boost::asio::steady_timer wait{io_, pause};
                    co_await wait.async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, error));
                }
            }
            if (error)
            {
                co_return;
            }
            auto request = parser.release();
            unsigned status{500};
            bool hang{false};
            {
                const std::scoped_lock lock{mutex_};
                requests_.push_back({.method = std::string{request.method_string()},
                                     .target = std::string{request.target()},
                                     .authorization = std::string{request[http::field::authorization]},
                                     .content_type = std::string{request[http::field::content_type]},
                                     .body = request.body()});
                hang = hang_;
                if (const auto it = answers_.find(std::string{request.method_string()}); it != answers_.end())
                {
                    status = it->second;
                }
            }
            if (hang)
            {
                boost::asio::steady_timer forever{io_, std::chrono::hours{1}};
                co_await forever.async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, error));
                co_return;
            }
            http::response<http::empty_body> response{static_cast<http::status>(status), request.version()};
            response.keep_alive(request.keep_alive());
            response.prepare_payload();
            co_await http::async_write(
                stream, response, boost::asio::redirect_error(boost::asio::use_awaitable, error));
            if (error or not request.keep_alive())
            {
                co_return;
            }
        }
    }

    bool tls_;
    std::string address_;
    boost::asio::io_context io_;
    boost::asio::ssl::context ssl_{boost::asio::ssl::context::tls_server};
    boost::asio::ip::tcp::acceptor acceptor_;
    mutable std::mutex mutex_;
    std::map<std::string, unsigned> answers_;
    bool hang_{false};
    std::size_t piece_{0};
    std::chrono::milliseconds pause_{0};
    std::vector<DavRequest> requests_;
    std::thread thread_;
};
} // namespace Pbox::Testing
