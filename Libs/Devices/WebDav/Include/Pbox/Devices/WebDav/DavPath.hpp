// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include <string_view>

namespace Pbox
{
/// Where a WebDAV folder lives, taken apart for the connection.
struct DavAddress
{
    bool tls{false};
    std::string host;
    std::string port;
    /// The folder's path as written in the address, without a trailing "/".
    std::string base_path;
    bool operator==(const DavAddress &) const = default;
};

/// Takes "https://host[:port]/path" apart. Throws std::invalid_argument for anything else.
DavAddress parseDavUrl(std::string_view url);

/**
 * The request path for something inside the folder, such as "mein-event/x.jpg".
 *
 * Each segment of the remote path is percent-encoded. The base path is used
 * as it is written, because it may already be encoded. An empty remote path
 * gives the folder itself.
 */
std::string davPath(const DavAddress &address, std::string_view remote_path);
} // namespace Pbox
