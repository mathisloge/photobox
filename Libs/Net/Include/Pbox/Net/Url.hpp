// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include <string_view>

namespace Pbox
{
/// Where a server lives, taken apart for the connection.
struct HttpAddress
{
    bool tls{false};
    std::string host;
    std::string port;
    /// The path as written in the address, without a trailing "/".
    std::string base_path;
    bool operator==(const HttpAddress &) const = default;
};

/**
 * Takes "http[s]://host[:port][/path]" apart.
 *
 * A user name, a query, a fragment, an IPv6 address or a port outside 1 to
 * 65535 is refused, because a user name would end up in error messages and
 * the box logs in on its own. So is what is no valid address, such as a host
 * with a space or a backslash. Throws std::invalid_argument, whose message
 * never holds a user name or password.
 */
HttpAddress parseHttpUrl(std::string_view url);

/**
 * The address as it may be logged or shown, without a user name and password.
 *
 * Anything that is no address, such as a CUPS queue name, stays as it is.
 * An address too broken to read loses everything between "://" and its last "@".
 */
std::string withoutUserInfo(std::string_view address);

/// Percent-encodes one path segment, so names with spaces or umlauts work in a request.
std::string encodeSegment(std::string_view segment);
} // namespace Pbox
