// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Net/Url.hpp"
#include <algorithm>
#include <format>
#include <stdexcept>
#include <boost/url/parse.hpp>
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
    std::string encoded;
    for (const char c : segment)
    {
        const auto byte = static_cast<unsigned char>(c);
        const bool unreserved = (c >= 'a' and c <= 'z') or (c >= 'A' and c <= 'Z') or (c >= '0' and c <= '9') or
                                c == '-' or c == '_' or c == '.' or c == '~';
        encoded += unreserved ? std::string(1, c) : std::format("%{:02X}", byte);
    }
    return encoded;
}

HttpAddress parseHttpUrl(std::string_view url)
{
    HttpAddress address;
    std::string_view rest;
    if (url.starts_with("https://"))
    {
        address.tls = true;
        rest = url.substr(8);
    }
    else if (url.starts_with("http://"))
    {
        rest = url.substr(7);
    }
    else
    {
        throw std::invalid_argument{std::format("'{}' is not an http:// or https:// address", url)};
    }
    const auto slash = rest.find('/');
    const auto authority = rest.substr(0, slash);
    auto path = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash);
    // A user name in the address would end up in error messages, and the box sends it on its own.
    if (authority.contains('@') or authority.contains('[') or rest.contains('?') or rest.contains('#'))
    {
        throw std::invalid_argument{"The address must not hold a user name, a query or an IPv6 address"};
    }
    const auto colon = authority.rfind(':');
    address.host = std::string{authority.substr(0, colon)};
    if (colon == std::string_view::npos)
    {
        address.port = address.tls ? "443" : "80";
    }
    else
    {
        address.port = std::string{authority.substr(colon + 1)};
    }
    // A port is a number from 1 to 65535. A longer digit string would not even fit an int.
    const bool digits = not address.port.empty() and address.port.size() <= 5 and
                        std::ranges::all_of(address.port, [](char c) { return c >= '0' and c <= '9'; });
    if (address.host.empty() or not digits or std::stoi(address.port) < 1 or std::stoi(address.port) > 65535)
    {
        throw std::invalid_argument{std::format("'{}' names no server", url)};
    }
    while (path.ends_with('/'))
    {
        path.remove_suffix(1);
    }
    address.base_path = std::string{path};
    return address;
}

} // namespace Pbox
