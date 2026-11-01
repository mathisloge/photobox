// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include <string_view>
#include <Pbox/Net/Url.hpp>

namespace Pbox
{
/**
 * The request path for something inside the folder, such as "mein-event/x.jpg".
 *
 * Each segment of the remote path is percent-encoded. The base path is used
 * as it is written, because it may already be encoded. An empty remote path
 * gives the folder itself.
 */
std::string davPath(const HttpAddress &address, std::string_view remote_path);
} // namespace Pbox
