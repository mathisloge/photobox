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
#include <string_view>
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
 * the streams, slow the answers down, send the stream in chunks, and stop and
 * start the server again on the same port.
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

    /// The same in the form devices sent before ESPHome 2026.1.3, with no name_id.
    void pushLegacyButton(bool pressed)
    {
        push(std::format("event: state\ndata: {{\"id\":\"binary_sensor-phototriggerbutton\",\"value\":{}}}\n\n",
                         pressed ? "true" : "false"));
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

    /// Streams opened from now on use chunked transfer encoding, as ESPHome's own server may.
    void useChunks()
    {
        const std::scoped_lock lock{mutex_};
        chunked_ = true;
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
    static constexpr std::size_t kChunkSize = 40;

    struct Stream
    {
        // The serving coroutine and the list of streams both hold the socket, and either may end first.
        std::shared_ptr<Socket> socket;
        bool chunked{false};
    };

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
            if (stream.chunked)
            {
                // Small chunks cut lines apart, so a client that does not decode them reads broken events.
                // They go out in one write, so one read of the client spans many of them.
                std::string framed;
                for (std::size_t start = 0; start < text.size(); start += kChunkSize)
                {
                    const auto piece = std::string_view{text}.substr(start, kChunkSize);
                    framed += std::format("{:x}\r\n{}\r\n", piece.size(), piece);
                }
                boost::asio::write(*stream.socket, boost::asio::buffer(framed), ignored);
            }
            else
            {
                boost::asio::write(*stream.socket, boost::asio::buffer(text), ignored);
            }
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
            // A stream outlives its request, so the socket is shared with the list of streams.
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
            bool chunked{false};
            {
                const std::scoped_lock lock{mutex_};
                chunked = chunked_;
            }
            const std::string head =
                std::format("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\n"
                            "Connection: close\r\n{}\r\n",
                            chunked ? "Transfer-Encoding: chunked\r\n" : "");
            boost::asio::write(*socket, boost::asio::buffer(head), error);
            {
                const std::scoped_lock lock{mutex_};
                ++streams_opened_;
            }
            streams_.push_back({.socket = socket, .chunked = chunked});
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
    std::list<Stream> streams_;
    mutable std::mutex mutex_;
    bool silent_{false};
    bool chunked_{false};
    std::chrono::milliseconds delay_{0};
    std::size_t streams_opened_{0};
    std::vector<std::string> posts_;
    std::thread thread_;
};
} // namespace Pbox::Testing
