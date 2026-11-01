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
 * A user name, a query, an IPv6 address or a port outside 1 to 65535 is
 * refused, because a user name would end up in error messages and the box
 * logs in on its own. Throws std::invalid_argument.
 */
HttpAddress parseHttpUrl(std::string_view url);

/// Percent-encodes one path segment, so names with spaces or umlauts work in a request.
std::string encodeSegment(std::string_view segment);
} // namespace Pbox
