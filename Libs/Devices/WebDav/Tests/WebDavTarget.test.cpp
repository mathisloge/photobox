// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>
#include <Pbox/Devices/WebDav/WebDavTarget.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>
#include "FakeDav.hpp"

using namespace std::chrono_literals;
using Catch::Matchers::ContainsSubstring;

namespace
{
// A target that is always shut down, so a failing check never ends in its destructor's terminate.
struct TargetRig
{
    explicit TargetRig(Pbox::WebDavOptions options)
        : target{std::move(options)}
    {
        std::ofstream{photo} << "jpeg bytes";
        std::ofstream{dir.path() / "x.CR3"} << "raw bytes";
    }
    TargetRig(const TargetRig &) = delete;
    TargetRig &operator=(const TargetRig &) = delete;
    TargetRig(TargetRig &&) = delete;
    TargetRig &operator=(TargetRig &&) = delete;
    ~TargetRig()
    {
        stdexec::sync_wait(target.shutdown());
    }

    // The local file name picks the file on disk, the remote name only where it lands.
    void upload(std::string name = "x.jpg", const std::string &local = "x.jpg")
    {
        stdexec::sync_wait(target.upload({.file = dir.path() / local, .remote_path = "mein-event/" + name}));
    }

    Pbox::Testing::TempDir dir;
    std::filesystem::path photo = dir.path() / "x.jpg";
    Pbox::WebDavTarget target;
};

Pbox::WebDavOptions options(const Pbox::Testing::FakeDav &server)
{
    return {.url = server.url("/dav/Photobox"), .user = "box", .password = "secret"};
}

std::string certificates()
{
    return PHOTOBOX_TEST_CERTIFICATES;
}
} // namespace

TEST_CASE("an upload creates the event folder and puts the file", "[webdav]")
{
    const Pbox::Testing::FakeDav server;
    TargetRig rig{options(server)};
    rig.upload();
    auto requests = server.requests();
    REQUIRE(requests.size() == 2);
    REQUIRE(requests[0].method == "MKCOL");
    REQUIRE(requests[0].target == "/dav/Photobox/mein-event");
    REQUIRE(requests[1].method == "PUT");
    REQUIRE(requests[1].target == "/dav/Photobox/mein-event/x.jpg");
    REQUIRE(requests[1].body == "jpeg bytes");
    for (const auto &request : requests)
    {
        // base64 of "box:secret"
        REQUIRE(request.authorization == "Basic Ym94OnNlY3JldA==");
    }
    rig.upload("y.jpg");
    requests = server.requests();
    REQUIRE(requests.size() == 3);
    REQUIRE(requests[2].method == "PUT");
}

TEST_CASE("a RAW is uploaded as plain bytes", "[webdav]")
{
    const Pbox::Testing::FakeDav server;
    TargetRig rig{options(server)};
    rig.upload("x.CR3", "x.CR3");
    rig.upload("x.jpg", "x.jpg");
    const auto requests = server.requests();
    REQUIRE(requests.size() == 3);
    REQUIRE(requests[1].method == "PUT");
    REQUIRE(requests[1].content_type == "application/octet-stream");
    REQUIRE(requests[2].method == "PUT");
    REQUIRE(requests[2].content_type == "image/jpeg");
}

TEST_CASE("existing folders are fine", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    server.answer("MKCOL", 405);
    TargetRig rig{options(server)};
    REQUIRE_NOTHROW(rig.upload());
}

TEST_CASE("a missing upload folder is named", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    server.answer("MKCOL", 409);
    TargetRig rig{options(server)};
    REQUIRE_THROWS_WITH(rig.upload(),
                        ContainsSubstring("does not exist") and ContainsSubstring(server.url("/dav/Photobox")));
}

TEST_CASE("a refused password fails the upload", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    server.answer("MKCOL", 401);
    TargetRig rig{options(server)};
    REQUIRE_THROWS_WITH(rig.upload(), ContainsSubstring("refused the user or the password"));
}

TEST_CASE("https checks the certificate", "[webdav]")
{
    const Pbox::Testing::FakeDav server{true};
    {
        auto trusted = options(server);
        trusted.ca_file = certificates() + "/ca.pem";
        TargetRig rig{trusted};
        REQUIRE_NOTHROW(rig.upload());
    }
    TargetRig rig{options(server)};
    REQUIRE_THROWS_WITH(rig.upload(), ContainsSubstring("certificate"));
}

TEST_CASE("a server that never answers fails after the timeout", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    server.hang();
    auto slow = options(server);
    slow.timeout = 1s;
    TargetRig rig{slow};
    const auto started = std::chrono::steady_clock::now();
    REQUIRE_THROWS(rig.upload());
    REQUIRE(std::chrono::steady_clock::now() - started < 3s);
}

TEST_CASE("a stopped upload completes at once", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    server.hang();
    TargetRig rig{options(server)};
    exec::async_scope scope;
    std::atomic_bool stopped{false};
    scope.spawn(rig.target.upload({.file = rig.photo, .remote_path = "mein-event/x.jpg"}) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) |
                stdexec::upon_stopped([&]() noexcept { stopped = true; }));
    // Waits until the request is on its way, so the stop cancels a running step.
    for (int i = 0; i < 200 and server.requests().empty(); ++i)
    {
        std::this_thread::sleep_for(10ms);
    }
    REQUIRE_FALSE(server.requests().empty());
    const auto stop_requested = std::chrono::steady_clock::now();
    scope.request_stop();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(stopped);
    REQUIRE(std::chrono::steady_clock::now() - stop_requested < 100ms);
    const auto shutdown_started = std::chrono::steady_clock::now();
    stdexec::sync_wait(rig.target.shutdown());
    REQUIRE(std::chrono::steady_clock::now() - shutdown_started < 1s);
}

TEST_CASE("an unreachable server fails the upload", "[webdav]")
{
    std::optional<Pbox::Testing::FakeDav> server{std::in_place};
    auto gone = options(*server);
    server.reset();
    TargetRig rig{gone};
    REQUIRE_THROWS_WITH(rig.upload(), ContainsSubstring("127.0.0.1"));
}

TEST_CASE("shutdown stops an upload that is still running", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    server.hang();
    TargetRig rig{options(server)};
    exec::async_scope scope;
    std::atomic_bool stopped{false};
    scope.spawn(rig.target.upload({.file = rig.photo, .remote_path = "mein-event/x.jpg"}) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) |
                stdexec::upon_stopped([&]() noexcept { stopped = true; }));
    for (int i = 0; i < 200 and server.requests().empty(); ++i)
    {
        std::this_thread::sleep_for(10ms);
    }
    REQUIRE_FALSE(server.requests().empty());
    // Nobody stops the upload itself. The shutdown has to.
    const auto started = std::chrono::steady_clock::now();
    stdexec::sync_wait(rig.target.shutdown());
    REQUIRE(std::chrono::steady_clock::now() - started < 1s);
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(stopped);
}

TEST_CASE("an unreadable certificate file is named", "[webdav]")
{
    REQUIRE_THROWS_WITH(
        Pbox::WebDavTarget(
            {.url = "https://127.0.0.1/dav", .user = "a", .password = "b", .ca_file = "/no/such/ca.pem"}),
        ContainsSubstring("/no/such/ca.pem"));
}

TEST_CASE("a server name is looked up", "[webdav]")
{
    const Pbox::Testing::FakeDav server;
    auto by_name = options(server);
    by_name.url.replace(by_name.url.find("127.0.0.1"), 9, "localhost");
    TargetRig rig{by_name};
    REQUIRE_NOTHROW(rig.upload());
    REQUIRE(server.requests().size() == 2);
}

TEST_CASE("a name that does not exist fails the upload", "[webdav]")
{
    TargetRig rig{{.url = "http://no-such-host.invalid/dav", .user = "a", .password = "b", .timeout = 5s}};
    REQUIRE_THROWS_WITH(rig.upload(), ContainsSubstring("no-such-host.invalid"));
}

TEST_CASE("a slow line that keeps moving gets the whole photo", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    // About 3 seconds for the photo, three times the timeout, but never a second without progress.
    server.throttle(32 * 1024, 8ms);
    auto slow = options(server);
    slow.timeout = 1s;
    TargetRig rig{slow};
    const std::string big(12 * 1024 * 1024, 'x');
    std::ofstream{rig.photo, std::ios::trunc | std::ios::binary} << big;
    REQUIRE_NOTHROW(rig.upload());
    REQUIRE(server.requests().back().body.size() == big.size());
}

TEST_CASE("a certificate for another name is refused", "[webdav]")
{
    // The test certificate names localhost and 127.0.0.1, not 127.0.0.2.
    const Pbox::Testing::FakeDav server{true, "127.0.0.2"};
    auto trusted = options(server);
    trusted.ca_file = certificates() + "/ca.pem";
    TargetRig rig{trusted};
    REQUIRE_THROWS_WITH(rig.upload(), ContainsSubstring("certificate"));
}

TEST_CASE("an upload over an existing photo is fine", "[webdav]")
{
    Pbox::Testing::FakeDav server;
    // A server answers 204 when the photo was already there, for example after a restart cut the answer off.
    server.answer("PUT", 204);
    TargetRig rig{options(server)};
    REQUIRE_NOTHROW(rig.upload());
}
