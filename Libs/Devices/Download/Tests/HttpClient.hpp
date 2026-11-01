// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <cstddef>
#include <string>
#include <boost/asio/connect.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/read.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

namespace Pbox::Testing
{
/// A phone for one test: one connection to the server, asked in turn and answered in turn.
class HttpClient
{
  public:
    /// A small receive buffer makes the phone a slow reader, whose data piles up at the server.
    explicit HttpClient(unsigned short port, int receive_buffer = 0)
    {
        socket_.open(boost::asio::ip::tcp::v4());
        if (receive_buffer > 0)
        {
            socket_.set_option(boost::asio::socket_base::receive_buffer_size{receive_buffer});
        }
        socket_.connect({boost::asio::ip::make_address("127.0.0.1"), port});
    }

    /// Reads at most this many bytes, as a phone that starts a download.
    void readSome(std::size_t bytes)
    {
        std::string data(bytes, '\0');
        socket_.read_some(boost::asio::buffer(data));
    }

    /// Reads at most this many bytes, or less once the server closes, and says how much came.
    std::size_t readUpTo(std::size_t bytes)
    {
        std::string data(bytes, '\0');
        // The end of the stream only means the server is done, so it is no failure here.
        boost::system::error_code end;
        return boost::asio::read(socket_, boost::asio::buffer(data), end);
    }

    /// Reads until the server closes, and says how much came.
    std::size_t drain()
    {
        std::size_t total{0};
        std::array<char, 64 * 1024> chunk{};
        boost::system::error_code error;
        while (not error)
        {
            total += socket_.read_some(boost::asio::buffer(chunk), error);
        }
        return total;
    }

    boost::beast::http::response<boost::beast::http::string_body> get(
        const std::string &target, boost::beast::http::verb method = boost::beast::http::verb::get)
    {
        namespace http = boost::beast::http;
        http::request<http::empty_body> request{method, target, 11};
        request.set(http::field::host, "127.0.0.1");
        http::write(socket_, request);
        return response(method == http::verb::head);
    }

    /// Reads the next answer, for example after sendRaw().
    boost::beast::http::response<boost::beast::http::string_body> response(bool head = false)
    {
        namespace http = boost::beast::http;
        http::response_parser<http::string_body> parser;
        parser.body_limit(64 * 1024 * 1024);
        // A HEAD answer has headers only, though it names the body's length.
        parser.skip(head);
        http::read(socket_, buffer_, parser);
        return parser.release();
    }

    /// Sends raw bytes, such as half a request.
    void sendRaw(const std::string &bytes)
    {
        boost::asio::write(socket_, boost::asio::buffer(bytes));
    }

    /// True once the server closed the connection.
    bool closedByServer()
    {
        char byte{};
        boost::system::error_code error;
        socket_.read_some(boost::asio::buffer(&byte, 1), error);
        return error == boost::asio::error::eof or error == boost::asio::error::connection_reset;
    }

  private:
    boost::asio::io_context io_;
    boost::asio::ip::tcp::socket socket_{io_};
    boost::beast::flat_buffer buffer_;
};

/// One request on a connection of its own.
inline boost::beast::http::response<boost::beast::http::string_body> fetch(
    unsigned short port, const std::string &target, boost::beast::http::verb method = boost::beast::http::verb::get)
{
    HttpClient client{port};
    return client.get(target, method);
}
} // namespace Pbox::Testing
