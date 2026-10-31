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
    explicit FakeDav(bool tls = false)
        : tls_{tls}
        , acceptor_{io_, {boost::asio::ip::make_address("127.0.0.1"), 0}}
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
        return std::format("{}://127.0.0.1:{}{}", tls_ ? "https" : "http", acceptor_.local_endpoint().port(), path);
    }

    void answer(const std::string &method, unsigned status)
    {
        const std::scoped_lock lock{mutex_};
        answers_[method] = status;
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
            http::request<http::string_body> request;
            boost::system::error_code error;
            co_await http::async_read(
                stream, buffer, request, boost::asio::redirect_error(boost::asio::use_awaitable, error));
            if (error)
            {
                co_return;
            }
            unsigned status{500};
            bool hang{false};
            {
                const std::scoped_lock lock{mutex_};
                requests_.push_back({.method = std::string{request.method_string()},
                                     .target = std::string{request.target()},
                                     .authorization = std::string{request[http::field::authorization]},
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
    boost::asio::io_context io_;
    boost::asio::ssl::context ssl_{boost::asio::ssl::context::tls_server};
    boost::asio::ip::tcp::acceptor acceptor_;
    mutable std::mutex mutex_;
    std::map<std::string, unsigned> answers_;
    bool hang_{false};
    std::vector<DavRequest> requests_;
    std::thread thread_;
};
} // namespace Pbox::Testing
