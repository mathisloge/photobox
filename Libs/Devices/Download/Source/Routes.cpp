// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Routes.hpp"
#include <algorithm>
#include <charconv>
#include "Pages.hpp"

namespace Pbox::Download
{
namespace
{
namespace http = boost::beast::http;

// A number without a leading zero, so one photo has exactly one link.
std::size_t photoNumber(std::string_view name)
{
    if (not name.ends_with(".jpg"))
    {
        return 0;
    }
    name.remove_suffix(4);
    if (name.empty() or name.front() == '0' or
        not std::ranges::all_of(name, [](char c) { return c >= '0' and c <= '9'; }))
    {
        return 0;
    }
    std::size_t number{0};
    const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), number);
    if (error != std::errc{} or end != name.data() + name.size())
    {
        return 0;
    }
    return number;
}
} // namespace

Answer route(http::verb method, std::string_view target)
{
    if (method != http::verb::get and method != http::verb::head)
    {
        return {.kind = Answer::Kind::MethodNotAllowed};
    }
    std::string_view query;
    if (const auto mark = target.find('?'); mark != std::string_view::npos)
    {
        query = target.substr(mark + 1);
        target = target.substr(0, mark);
    }
    constexpr std::string_view kPrefix = "/d/";
    if (not target.starts_with(kPrefix))
    {
        return {};
    }
    target.remove_prefix(kPrefix.size());
    const auto slash = target.find('/');
    const auto id = target.substr(0, slash);
    if (not isPageId(id))
    {
        return {};
    }
    if (slash == std::string_view::npos)
    {
        return {.kind = Answer::Kind::Redirect, .page_id = std::string{id}};
    }
    const auto rest = target.substr(slash + 1);
    if (rest.empty())
    {
        return {.kind = Answer::Kind::Page, .page_id = std::string{id}};
    }
    const auto number = photoNumber(rest);
    if (number == 0)
    {
        return {};
    }
    return {.kind = Answer::Kind::Photo, .page_id = std::string{id}, .photo = number, .save = query == "save"};
}
} // namespace Pbox::Download
