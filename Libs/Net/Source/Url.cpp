// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Net/Url.hpp"
#include <algorithm>
#include <format>
#include <stdexcept>
#include <boost/url/encode.hpp>
#include <boost/url/parse.hpp>
#include <boost/url/rfc/unreserved_chars.hpp>
#include <boost/url/url.hpp>

namespace Pbox
{
std::string withoutUserInfo(std::string_view address)
{
    if (auto parsed = boost::urls::parse_uri(address))
    {
        boost::urls::url readable{*parsed};
        readable.remove_userinfo();
        return std::string{readable.buffer()};
    }
    // Too broken for the parser, but a password may still sit before an "@".
    const auto scheme_end = address.find("://");
    if (scheme_end == std::string_view::npos)
    {
        return std::string{address};
    }
    // The last "@", because a password typed by hand may hold "@" or "/" itself. Cutting too much only loses text.
    const auto at = address.rfind('@');
    if (at == std::string_view::npos or at < scheme_end)
    {
        return std::string{address};
    }
    return std::string{address.substr(0, scheme_end + 3)} + std::string{address.substr(at + 1)};
}

std::string encodeSegment(std::string_view segment)
{
    return boost::urls::encode(segment, boost::urls::unreserved_chars);
}

HttpAddress parseHttpUrl(std::string_view url)
{
    const auto parsed = boost::urls::parse_uri(url);
    if (not parsed)
    {
        throw std::invalid_argument{std::format("'{}' cannot be read as an address", withoutUserInfo(url))};
    }
    const std::string_view scheme = parsed->scheme();
    if (scheme != "http" and scheme != "https")
    {
        throw std::invalid_argument{std::format("'{}' is not an http:// or https:// address", withoutUserInfo(url))};
    }
    // A user name in the address would end up in error messages, and the box sends it on its own.
    if (parsed->has_userinfo() or parsed->has_query() or parsed->has_fragment())
    {
        throw std::invalid_argument{"The address must not hold a user name, a query or a fragment"};
    }
    if (parsed->host_type() == boost::urls::host_type::ipv6 or parsed->host_type() == boost::urls::host_type::ipvfuture)
    {
        throw std::invalid_argument{"The address must not hold an IPv6 address"};
    }
    HttpAddress address;
    address.tls = scheme == "https";
    address.host = std::string{std::string_view{parsed->encoded_host()}};
    // A percent sign would reach the name lookup as it is, and no server is called that.
    if (address.host.contains('%'))
    {
        throw std::invalid_argument{std::format("'{}' names no server", url)};
    }
    if (parsed->has_port())
    {
        address.port = std::string{std::string_view{parsed->port()}};
    }
    else
    {
        address.port = address.tls ? "443" : "80";
    }
    // A port is a number from 1 to 65535. A longer digit string would not even fit an int.
    const bool digits = not address.port.empty() and address.port.size() <= 5 and
                        std::ranges::all_of(address.port, [](char c) { return c >= '0' and c <= '9'; });
    if (address.host.empty() or not digits or std::stoi(address.port) < 1 or std::stoi(address.port) > 65535)
    {
        throw std::invalid_argument{std::format("'{}' names no server", url)};
    }
    std::string_view path = parsed->encoded_path();
    while (path.ends_with('/'))
    {
        path.remove_suffix(1);
    }
    address.base_path = std::string{path};
    return address;
}

} // namespace Pbox
