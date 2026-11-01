// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <boost/beast/http/verb.hpp>

namespace Pbox::Download
{
/// What a request asks for. A request path never becomes a file path, only a page and a number.
struct Answer
{
    enum class Kind
    {
        Page,
        Photo,
        Redirect,
        NotFound,
        MethodNotAllowed,
    };
    Kind kind{Kind::NotFound};
    std::string page_id{};
    /// Counted from 1 in the order the photos were added, as PagePhoto::number.
    std::size_t photo{0};
    /// The photo goes out as an attachment, so the phone saves it.
    bool save{false};
};

/// Reads only the method and the target, and never touches the disk.
Answer route(boost::beast::http::verb method, std::string_view target);
} // namespace Pbox::Download
