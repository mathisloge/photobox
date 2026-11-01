// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/WebDav/DavPath.hpp"
#include <Pbox/Net/Url.hpp>

namespace Pbox
{
std::string davPath(const HttpAddress &address, std::string_view remote_path)
{
    std::string path = address.base_path;
    while (not remote_path.empty())
    {
        const auto slash = remote_path.find('/');
        path += '/';
        path += encodeSegment(remote_path.substr(0, slash));
        remote_path = slash == std::string_view::npos ? std::string_view{} : remote_path.substr(slash + 1);
    }
    return path.empty() ? std::string{"/"} : path;
}
} // namespace Pbox
