// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Routes.hpp"
#include <string>
#include <catch2/catch_test_macros.hpp>

using Pbox::Download::Answer;
using Pbox::Download::route;
namespace http = boost::beast::http;

namespace
{
const std::string kId = "0123456789abcdef0123456789abcdef";
}

TEST_CASE("page and photo routes", "[download][routes]")
{
    const auto page = route(http::verb::get, "/d/" + kId + "/");
    REQUIRE(page.kind == Answer::Kind::Page);
    REQUIRE(page.page_id == kId);
    REQUIRE(route(http::verb::get, "/d/" + kId).kind == Answer::Kind::Redirect);
    const auto photo = route(http::verb::get, "/d/" + kId + "/2.jpg");
    REQUIRE(photo.kind == Answer::Kind::Photo);
    REQUIRE(photo.photo == 2);
    REQUIRE_FALSE(photo.save);
    const auto save = route(http::verb::head, "/d/" + kId + "/2.jpg?save");
    REQUIRE(save.kind == Answer::Kind::Photo);
    REQUIRE(save.photo == 2);
    REQUIRE(save.save);
}

TEST_CASE("everything else is not found", "[download][routes]")
{
    for (const auto &target : {std::string{"/"},
                               std::string{"/d/"},
                               "/d/" + kId + "/0.jpg",
                               "/d/" + kId + "/02.jpg",
                               "/d/" + kId + "/x.jpg",
                               "/d/" + kId + "/1.png",
                               "/d/" + kId + "/../" + kId + "/1.jpg",
                               std::string{"/d/%2e%2e/1.jpg"},
                               std::string{"/photos/a.jpg"},
                               "/d/" + kId.substr(1) + "/",
                               std::string{"/d/0123456789ABCDEF0123456789ABCDEF/"},
                               "//d/" + kId + "/",
                               "/d/" + kId + "/1.jpg/x"})
    {
        CAPTURE(target);
        REQUIRE(route(http::verb::get, target).kind == Answer::Kind::NotFound);
    }
}

TEST_CASE("only GET and HEAD", "[download][routes]")
{
    REQUIRE(route(http::verb::post, "/d/" + kId + "/").kind == Answer::Kind::MethodNotAllowed);
    REQUIRE(route(http::verb::delete_, "/d/" + kId + "/1.jpg").kind == Answer::Kind::MethodNotAllowed);
}
