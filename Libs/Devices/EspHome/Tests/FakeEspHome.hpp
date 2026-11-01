// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <format>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

namespace Pbox::Testing
{
/**
 * An ESPHome web server for one test.
 *
 * It answers GET /events with an endless event stream and pings every open
 * stream, and records every POST. The test can push events, drop or silence
 * the streams, slow the answers down, and stop and start the server again on
 * the same port.
 */
class FakeEspHome
{
  public:
    FakeEspHome()
        : acceptor_{io_, {boost::asio::ip::make_address("127.0.0.1"), 0}}
        , port_{acceptor_.local_endpoint().port()}
    {
        boost::asio::co_spawn(io_, accept(), boost::asio::detached);
        boost::asio::co_spawn(io_, ping(), boost::asio::detached);
        thread_ = std::thread{[this] { io_.run(); }};
    }
    FakeEspHome(const FakeEspHome &) = delete;
    FakeEspHome &operator=(const FakeEspHome &) = delete;
    FakeEspHome(FakeEspHome &&) = delete;
    FakeEspHome &operator=(FakeEspHome &&) = delete;
    ~FakeEspHome()
    {
        io_.stop();
        thread_.join();
    }

    std::string url() const
    {
        return std::format("http://127.0.0.1:{}", port_);
    }

    /// Sends a state event of the buzzer's button to every open stream.
    void pushButton(bool pressed)
    {
        push(std::format("event: state\ndata: {{\"id\":\"binary_sensor-phototriggerbutton\","
                         "\"name_id\":\"binary_sensor/PhotoTriggerButton\",\"value\":{},\"state\":\"{}\"}}\n\n",
                         pressed ? "true" : "false",
                         pressed ? "ON" : "OFF"));
    }

    void push(std::string text)
    {
        run([this, text = std::move(text)] { send(text); });
    }

    void dropStreams()
    {
        run([this] { streams_.clear(); });
    }

    /// Keeps the streams open but sends nothing, not even pings.
    void silence()
    {
        const std::scoped_lock lock{mutex_};
        silent_ = true;
    }

    void slowAnswers(std::chrono::milliseconds delay)
    {
        const std::scoped_lock lock{mutex_};
        delay_ = delay;
    }

    /// Closes everything, like a device that is switched off.
    void stop()
    {
        run([this] {
            acceptor_.close();
            streams_.clear();
        });
    }

    /// Listens again on the same port, like a device that is back.
    void start()
    {
        run([this] {
            acceptor_ = boost::asio::ip::tcp::acceptor{io_};
            const boost::asio::ip::tcp::endpoint endpoint{boost::asio::ip::make_address("127.0.0.1"), port_};
            acceptor_.open(endpoint.protocol());
            acceptor_.set_option(boost::asio::socket_base::reuse_address{true});
            acceptor_.bind(endpoint);
            acceptor_.listen();
            boost::asio::co_spawn(io_, accept(), boost::asio::detached);
        });
    }

    std::size_t streamsOpened() const
    {
        const std::scoped_lock lock{mutex_};
        return streams_opened_;
    }

    std::vector<std::string> posts() const
    {
        const std::scoped_lock lock{mutex_};
        return posts_;
    }

  private:
    using Socket = boost::asio::ip::tcp::socket;

    template <class Function>
    void run(Function function)
    {
        std::promise<void> done;
        boost::asio::post(io_, [&] {
            function();
            done.set_value();
        });
        done.get_future().wait();
    }

    void send(const std::string &text)
    {
        for (const auto &stream : streams_)
        {
            boost::system::error_code ignored;
            boost::asio::write(*stream, boost::asio::buffer(text), ignored);
        }
    }

    boost::asio::awaitable<void> accept()
    {
        while (acceptor_.is_open())
        {
            boost::system::error_code error;
            auto socket =
                co_await acceptor_.async_accept(boost::asio::redirect_error(boost::asio::use_awaitable, error));
            if (error)
            {
                co_return;
            }
            boost::asio::co_spawn(io_, serve(std::make_shared<Socket>(std::move(socket))), boost::asio::detached);
        }
    }

    boost::asio::awaitable<void> serve(std::shared_ptr<Socket> socket)
    {
        namespace http = boost::beast::http;
        boost::beast::flat_buffer buffer;
        http::request<http::string_body> request;
        boost::system::error_code error;
        co_await http::async_read(
            *socket, buffer, request, boost::asio::redirect_error(boost::asio::use_awaitable, error));
        if (error)
        {
            co_return;
        }
        if (request.method() == http::verb::get and request.target() == "/events")
        {
            const std::string head = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\n"
                                     "Connection: close\r\n\r\n";
            boost::asio::write(*socket, boost::asio::buffer(head), error);
            {
                const std::scoped_lock lock{mutex_};
                ++streams_opened_;
            }
            streams_.push_back(socket);
            co_return;
        }
        std::chrono::milliseconds delay{0};
        {
            const std::scoped_lock lock{mutex_};
            posts_.emplace_back(request.target());
            delay = delay_;
        }
        boost::asio::steady_timer wait{io_, delay};
        co_await wait.async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, error));
        http::response<http::empty_body> response{http::status::ok, request.version()};
        response.keep_alive(false);
        response.prepare_payload();
        co_await http::async_write(*socket, response, boost::asio::redirect_error(boost::asio::use_awaitable, error));
    }

    // ESPHome pings its streams regularly, so a client can tell a quiet stream from a dead one.
    boost::asio::awaitable<void> ping()
    {
        boost::asio::steady_timer timer{io_};
        while (true)
        {
            timer.expires_after(std::chrono::milliseconds{100});
            boost::system::error_code error;
            co_await timer.async_wait(boost::asio::redirect_error(boost::asio::use_awaitable, error));
            bool silent{false};
            {
                const std::scoped_lock lock{mutex_};
                silent = silent_;
            }
            if (not silent)
            {
                send("event: ping\ndata: {}\n\n");
            }
        }
    }

    boost::asio::io_context io_;
    boost::asio::ip::tcp::acceptor acceptor_;
    unsigned short port_;
    std::list<std::shared_ptr<Socket>> streams_;
    mutable std::mutex mutex_;
    bool silent_{false};
    std::chrono::milliseconds delay_{0};
    std::size_t streams_opened_{0};
    std::vector<std::string> posts_;
    std::thread thread_;
};
} // namespace Pbox::Testing
