// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <Pbox/Devices/Download/DownloadServer.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>
#include "HttpClient.hpp"

using namespace std::chrono_literals;
namespace http = boost::beast::http;
using Pbox::Testing::fetch;
using Pbox::Testing::HttpClient;

namespace
{
const std::string kPhoto = "a photo, as the camera wrote it";

// A server on a free port in its own event folder, always shut down so a failing check never ends in terminate.
struct ServerRig
{
    explicit ServerRig(Pbox::DownloadServerOptions options = {})
        : server{withFolder(std::move(options))}
    {}
    ServerRig(const ServerRig &) = delete;
    ServerRig &operator=(const ServerRig &) = delete;
    ServerRig(ServerRig &&) = delete;
    ServerRig &operator=(ServerRig &&) = delete;
    ~ServerRig()
    {
        shutdown();
    }

    void shutdown()
    {
        if (not std::exchange(shut_down, true))
        {
            stdexec::sync_wait(server.shutdown());
        }
    }

    Pbox::DownloadServerOptions withFolder(Pbox::DownloadServerOptions options)
    {
        options.event_folder = folder();
        options.address = "http://127.0.0.1:1234";
        options.port = 0;
        std::filesystem::create_directories(options.event_folder / "photos");
        return options;
    }

    std::filesystem::path folder() const
    {
        return dir.path() / "event";
    }

    /// Writes a photo and shares it on a new page, then waits until the server serves it.
    Pbox::SharePage sharePhoto(const std::string &name)
    {
        std::ofstream{folder() / "photos" / name, std::ios::binary} << kPhoto;
        auto page = server.newPage();
        server.add(page.id, "photos/" + name);
        waitFor(page);
        return page;
    }

    void waitFor(const Pbox::SharePage &page)
    {
        const auto until = std::chrono::steady_clock::now() + 2s;
        while (fetch(server.port(), pagePath(page)).result() != http::status::ok)
        {
            REQUIRE(std::chrono::steady_clock::now() < until);
            std::this_thread::sleep_for(5ms);
        }
    }

    static std::string pagePath(const Pbox::SharePage &page)
    {
        return "/d/" + page.id + "/";
    }

    Pbox::Testing::TempDir dir;
    Pbox::DownloadServer server;
    bool shut_down{false};
};
} // namespace

TEST_CASE("a guest gets the page and the photo", "[download][server]")
{
    ServerRig rig;
    const auto page = rig.sharePhoto("2026-11-14_20-15-03_single_photo.jpg");
    const auto html = fetch(rig.server.port(), ServerRig::pagePath(page));
    REQUIRE(html.result() == http::status::ok);
    REQUIRE(html[http::field::content_type] == "text/html; charset=utf-8");
    REQUIRE(html[http::field::cache_control] == "no-store");
    REQUIRE(html[http::field::referrer_policy] == "no-referrer");
    REQUIRE(html["X-Content-Type-Options"] == "nosniff");
    REQUIRE(html["Content-Security-Policy"].starts_with("default-src 'none'"));
    REQUIRE(html.body().contains("/d/" + page.id + "/1.jpg"));

    const auto photo = fetch(rig.server.port(), ServerRig::pagePath(page) + "1.jpg");
    REQUIRE(photo.result() == http::status::ok);
    REQUIRE(photo[http::field::content_type] == "image/jpeg");
    REQUIRE(photo.body() == kPhoto);
    REQUIRE(photo[http::field::content_disposition].empty());

    const auto saved = fetch(rig.server.port(), ServerRig::pagePath(page) + "1.jpg?save");
    REQUIRE(saved[http::field::content_disposition] == "attachment; filename=\"2026-11-14_20-15-03_single_photo.jpg\"");

    const auto head = fetch(rig.server.port(), ServerRig::pagePath(page) + "1.jpg", http::verb::head);
    REQUIRE(head.result() == http::status::ok);
    REQUIRE(head[http::field::content_length] == std::to_string(kPhoto.size()));
    REQUIRE(head.body().empty());
}

TEST_CASE("a page without its slash is sent on to it", "[download][server]")
{
    ServerRig rig;
    const auto page = rig.sharePhoto("photo.jpg");
    const auto moved = fetch(rig.server.port(), "/d/" + page.id);
    REQUIRE(moved.result() == http::status::permanent_redirect);
    REQUIRE(moved[http::field::location] == ServerRig::pagePath(page));
}

TEST_CASE("an unknown page and a deleted file look alike", "[download][server]")
{
    ServerRig rig;
    const auto page = rig.sharePhoto("photo.jpg");
    const auto unknown = fetch(rig.server.port(), "/d/0123456789abcdef0123456789abcdef/");
    REQUIRE(unknown.result() == http::status::not_found);
    std::filesystem::remove(rig.folder() / "photos" / "photo.jpg");
    const auto deleted_page = fetch(rig.server.port(), ServerRig::pagePath(page));
    const auto deleted_photo = fetch(rig.server.port(), ServerRig::pagePath(page) + "1.jpg");
    REQUIRE(deleted_page.result() == http::status::not_found);
    REQUIRE(deleted_photo.result() == http::status::not_found);
    REQUIRE(deleted_page.body() == unknown.body());
    REQUIRE(deleted_photo.body() == unknown.body());
    REQUIRE(fetch(rig.server.port(), "/").body() == unknown.body());
}

TEST_CASE("keep-alive serves the page and two photos on one connection", "[download][server]")
{
    ServerRig rig;
    std::ofstream{rig.folder() / "photos" / "shot-1.jpg", std::ios::binary} << kPhoto;
    std::ofstream{rig.folder() / "photos" / "collage.jpg", std::ios::binary} << "the collage";
    const auto page = rig.server.newPage();
    rig.server.add(page.id, "photos/shot-1.jpg");
    rig.server.add(page.id, "photos/collage.jpg");
    rig.waitFor(page);
    HttpClient phone{rig.server.port()};
    const auto html = phone.get(ServerRig::pagePath(page)).body();
    // The collage was added last, so it shows first, under its own number.
    REQUIRE(html.find("2.jpg") < html.find("1.jpg"));
    REQUIRE(phone.get(ServerRig::pagePath(page) + "2.jpg").body() == "the collage");
    REQUIRE(phone.get(ServerRig::pagePath(page) + "1.jpg").body() == kPhoto);
}

TEST_CASE("a link works after a restart", "[download][server]")
{
    Pbox::Testing::TempDir dir;
    const auto folder = dir.path() / "event";
    std::filesystem::create_directories(folder / "photos");
    std::ofstream{folder / "photos" / "photo.jpg", std::ios::binary} << kPhoto;
    const Pbox::DownloadServerOptions options{.event_folder = folder, .address = "http://127.0.0.1:1234", .port = 0};
    std::string id;
    {
        Pbox::DownloadServer first{options};
        id = first.newPage().id;
        first.add(id, "photos/photo.jpg");
        stdexec::sync_wait(first.shutdown());
    }
    Pbox::DownloadServer second{options};
    const auto again = fetch(second.port(), "/d/" + id + "/1.jpg");
    stdexec::sync_wait(second.shutdown());
    REQUIRE(again.result() == http::status::ok);
    REQUIRE(again.body() == kPhoto);
}

TEST_CASE("a stalled phone is dropped and others are served", "[download][server]")
{
    ServerRig rig{{.idle_timeout = 300ms}};
    const auto page = rig.sharePhoto("photo.jpg");
    HttpClient stalled{rig.server.port()};
    stalled.sendRaw("GET /d/" + page.id + "/ HTTP/1.1\r\nHost: box\r\n");
    REQUIRE(fetch(rig.server.port(), ServerRig::pagePath(page)).result() == http::status::ok);
    const auto started = std::chrono::steady_clock::now();
    REQUIRE(stalled.closedByServer());
    REQUIRE(std::chrono::steady_clock::now() - started < 2s);
}

TEST_CASE("a kept connection is closed soon after its last answer", "[download][server]")
{
    ServerRig rig{{.keep_alive_timeout = 200ms}};
    const auto page = rig.sharePhoto("photo.jpg");
    HttpClient phone{rig.server.port()};
    REQUIRE(phone.get(ServerRig::pagePath(page)).result() == http::status::ok);
    const auto answered = std::chrono::steady_clock::now();
    REQUIRE(phone.closedByServer());
    // Well before the 15 s that a stalled transfer gets.
    REQUIRE(std::chrono::steady_clock::now() - answered < 2s);
}

TEST_CASE("too many phones at once", "[download][server]")
{
    // Anything on this machine that finds the port by chance takes one of the two places, and such a stranger was
    // seen once in a full test run. A server that really turned phones away too early fails every try.
    constexpr int kTries{5};
    bool two_answered{false};
    for (int attempt = 0; attempt < kTries and not two_answered; ++attempt)
    {
        ServerRig rig{{.max_connections = 2}};
        const auto page = rig.sharePhoto("photo.jpg");
        HttpClient first{rig.server.port()};
        HttpClient second{rig.server.port()};
        // Both are counted once they were answered. The answers are read outside REQUIRE, because REQUIRE would
        // report a stranger's turned-away phone as a failure instead of letting the loop try again.
        http::status first_answer{};
        http::status second_answer{};
        try
        {
            first_answer = first.get(ServerRig::pagePath(page)).result();
            second_answer = second.get(ServerRig::pagePath(page)).result();
        }
        catch (const boost::system::system_error &)
        {
            continue;
        }
        REQUIRE(first_answer == http::status::ok);
        REQUIRE(second_answer == http::status::ok);
        two_answered = true;
        HttpClient third{rig.server.port()};
        REQUIRE(third.closedByServer());
        REQUIRE(first.get(ServerRig::pagePath(page)).result() == http::status::ok);
    }
    REQUIRE(two_answered);
}

TEST_CASE("a body is refused", "[download][server]")
{
    ServerRig rig;
    const auto page = rig.sharePhoto("photo.jpg");
    HttpClient phone{rig.server.port()};
    phone.sendRaw("GET /d/" + page.id + "/ HTTP/1.1\r\nHost: box\r\nContent-Length: 10\r\n\r\n0123456789");
    REQUIRE(phone.response().result() == http::status::payload_too_large);
    REQUIRE(phone.closedByServer());
}

TEST_CASE("a big body is refused as well", "[download][server]")
{
    ServerRig rig;
    const auto page = rig.sharePhoto("photo.jpg");
    HttpClient phone{rig.server.port()};
    phone.sendRaw("GET /d/" + page.id + "/ HTTP/1.1\r\nHost: box\r\nContent-Length: 5000000\r\n\r\n");
    REQUIRE(phone.response().result() == http::status::payload_too_large);
}

namespace
{
// Large enough that the kernel's buffers cannot take it all, so the server has to wait for the phone.
constexpr std::size_t kBigPhoto = 32 * 1024 * 1024;

std::string sharedBigPhoto(ServerRig &rig)
{
    std::ofstream{rig.folder() / "photos" / "big.jpg", std::ios::binary} << std::string(kBigPhoto, 'x');
    const auto page = rig.server.newPage();
    rig.server.add(page.id, "photos/big.jpg");
    rig.waitFor(page);
    return ServerRig::pagePath(page) + "1.jpg";
}
} // namespace

TEST_CASE("a phone that stops reading mid-photo is dropped", "[download][server]")
{
    ServerRig rig{{.idle_timeout = 300ms}};
    const auto photo = sharedBigPhoto(rig);
    HttpClient walked_away{rig.server.port(), 4096};
    walked_away.sendRaw("GET " + photo + " HTTP/1.1\r\nHost: box\r\n\r\n");
    walked_away.readSome(1024);
    // Others are served while it stalls.
    REQUIRE(fetch(rig.server.port(), "/").result() == http::status::not_found);
    std::this_thread::sleep_for(1500ms);
    // The server gave up, so what is left to read ends long before the photo does.
    REQUIRE(walked_away.drain() < kBigPhoto);
}

TEST_CASE("a slow phone that keeps reading gets the whole photo", "[download][server]")
{
    // Every piece of progress starts the timeout over, so only a phone that stops reading is dropped.
    ServerRig rig{{.idle_timeout = 300ms}};
    const auto photo = sharedBigPhoto(rig);
    HttpClient slow{rig.server.port(), 4096};
    slow.sendRaw("GET " + photo + " HTTP/1.1\r\nHost: box\r\nConnection: close\r\n\r\n");
    std::size_t total{0};
    while (true)
    {
        const auto read = slow.readUpTo(1024 * 1024);
        total += read;
        if (read < 1024 * 1024)
        {
            break;
        }
        std::this_thread::sleep_for(100ms);
    }
    // Much longer than the timeout in all, yet the photo and its headers arrive whole.
    REQUIRE(total > kBigPhoto);
}

TEST_CASE("shutdown completes while a photo is half sent", "[download][server]")
{
    ServerRig rig;
    const auto photo = sharedBigPhoto(rig);
    HttpClient walked_away{rig.server.port(), 4096};
    walked_away.sendRaw("GET " + photo + " HTTP/1.1\r\nHost: box\r\n\r\n");
    walked_away.readSome(1024);
    std::this_thread::sleep_for(100ms);
    const auto started = std::chrono::steady_clock::now();
    rig.shutdown();
    REQUIRE(std::chrono::steady_clock::now() - started < 1s);
}

TEST_CASE("shutdown completes with connections open", "[download][server]")
{
    ServerRig rig;
    const auto page = rig.sharePhoto("photo.jpg");
    HttpClient first{rig.server.port()};
    HttpClient second{rig.server.port()};
    REQUIRE(first.get(ServerRig::pagePath(page)).result() == http::status::ok);
    REQUIRE(second.get(ServerRig::pagePath(page)).result() == http::status::ok);
    const auto started = std::chrono::steady_clock::now();
    rig.shutdown();
    REQUIRE(std::chrono::steady_clock::now() - started < 1s);
}

TEST_CASE("a taken port throws", "[download][server]")
{
    ServerRig rig;
    Pbox::Testing::TempDir dir;
    REQUIRE_THROWS_AS(Pbox::DownloadServer({.event_folder = dir.path(), .address = "x", .port = rig.server.port()}),
                      std::system_error);
}

TEST_CASE("newPage gives unguessable links", "[download][server]")
{
    ServerRig rig;
    std::set<std::string> ids;
    for (int i = 0; i < 1000; ++i)
    {
        const auto page = rig.server.newPage();
        REQUIRE(page.id.size() == 32);
        REQUIRE(page.id.find_first_not_of("0123456789abcdef") == std::string::npos);
        REQUIRE(page.url == "http://127.0.0.1:1234/d/" + page.id + "/");
        ids.insert(page.id);
    }
    REQUIRE(ids.size() == 1000);
}
