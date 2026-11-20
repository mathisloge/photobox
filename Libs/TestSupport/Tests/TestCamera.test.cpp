// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <optional>
#include <stdexcept>
#include <vector>
#include <Pbox/Imaging/FramePool.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

using Pbox::Testing::TestCamera;

namespace
{
struct CaptureResult
{
    std::optional<Pbox::EncodedImage> image;
    bool failed{false};
    bool stopped{false};
};

void spawnCapture(exec::async_scope &scope, TestCamera &camera, CaptureResult &result)
{
    scope.spawn(camera.capture() |
                stdexec::then([&](Pbox::CameraPhoto photo) { result.image = std::move(photo.jpeg); }) |
                stdexec::upon_error([&](std::exception_ptr) { result.failed = true; }) |
                stdexec::upon_stopped([&] { result.stopped = true; }));
}
} // namespace

TEST_CASE("a capture waits until the test completes it", "[testcamera]")
{
    TestCamera camera;
    exec::async_scope scope;
    CaptureResult result;
    spawnCapture(scope, camera, result);
    REQUIRE(camera.pendingCaptures() == 1);
    REQUIRE_FALSE(result.image.has_value());

    std::vector<std::byte> bytes(8, std::byte{1});
    const auto *data = bytes.data();
    camera.completeCapture(Pbox::EncodedImage{std::move(bytes)});
    REQUIRE(camera.pendingCaptures() == 0);
    REQUIRE(result.image.has_value());
    REQUIRE(result.image->bytes().data() == data);
}

TEST_CASE("a failed capture completes with an error", "[testcamera]")
{
    TestCamera camera;
    exec::async_scope scope;
    CaptureResult result;
    spawnCapture(scope, camera, result);
    camera.failCapture(std::make_exception_ptr(std::runtime_error{"lens cap"}));
    REQUIRE(result.failed);
}

TEST_CASE("a stopped capture completes with set_stopped", "[testcamera]")
{
    TestCamera camera;
    exec::async_scope scope;
    CaptureResult result;
    spawnCapture(scope, camera, result);
    scope.request_stop();
    REQUIRE(result.stopped);
    REQUIRE(camera.pendingCaptures() == 0);
}

TEST_CASE("a capture started after stop completes stopped right away", "[testcamera]")
{
    TestCamera camera;
    exec::async_scope scope;
    scope.request_stop();
    CaptureResult result;
    spawnCapture(scope, camera, result);
    REQUIRE(result.stopped);
    REQUIRE(camera.pendingCaptures() == 0);
}

TEST_CASE("frames reach the sink until it is cleared", "[testcamera]")
{
    TestCamera camera;
    Pbox::FramePool pool{{4, 4}, 4};
    int frames{0};
    camera.setLiveViewSink([&](Pbox::PooledFrame) { ++frames; });
    camera.pushFrame(*pool.acquire({4, 4}));
    camera.pushFrame(*pool.acquire({4, 4}));
    camera.setLiveViewSink({});
    camera.pushFrame(*pool.acquire({4, 4}));
    REQUIRE(frames == 2);
    REQUIRE(pool.available() == 4);
}

TEST_CASE("a sink may clear itself while it runs", "[testcamera]")
{
    TestCamera camera;
    Pbox::FramePool pool{{4, 4}, 2};
    int frames{0};
    camera.setLiveViewSink([&](Pbox::PooledFrame) {
        ++frames;
        camera.setLiveViewSink({});
    });
    camera.pushFrame(*pool.acquire({4, 4}));
    camera.pushFrame(*pool.acquire({4, 4}));
    REQUIRE(frames == 1);
}

TEST_CASE("health changes reach the observer", "[testcamera]")
{
    TestCamera camera;
    std::vector<Pbox::DeviceHealth> seen;
    camera.setHealthObserver([&](Pbox::DeviceHealth health) { seen.push_back(health); });
    camera.setHealth(Pbox::DeviceHealth::Connecting);
    camera.setHealth(Pbox::DeviceHealth::Connecting);
    REQUIRE(seen == std::vector{Pbox::DeviceHealth::Ok, Pbox::DeviceHealth::Connecting});
    REQUIRE(camera.health() == Pbox::DeviceHealth::Connecting);
}
