// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <chrono>
#include <optional>
#include <thread>
#include <vector>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Devices/FakeCamera.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;

TEST_CASE("live view delivers frames at the configured interval", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime(), {.frame_interval = 100ms}};
    int frames{0};
    camera.setLiveViewSink([&](Pbox::PooledFrame frame) {
        REQUIRE(frame.size() == Pbox::Size{1280, 720});
        ++frames;
    });
    manual.executor.advanceBy(1s);
    REQUIRE(frames >= 9);
    REQUIRE(frames <= 11);
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

TEST_CASE("a slow consumer makes the camera skip frames instead of allocating", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime(), {.frame_interval = 100ms, .live_view_buffers = 3}};
    std::vector<Pbox::PooledFrame> kept;
    camera.setLiveViewSink([&](Pbox::PooledFrame frame) { kept.push_back(std::move(frame)); });
    manual.executor.advanceBy(1s);
    REQUIRE(kept.size() == 3);
    kept.clear();
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

TEST_CASE("captures produce a JPEG of the configured size", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime()};
    std::optional<Pbox::EncodedImage> image;
    Pbox::Testing::drive(manual.executor, camera.capture() | stdexec::then([&](Pbox::EncodedImage captured) {
                                              image = std::move(captured);
                                          }));
    REQUIRE(image.has_value());
    REQUIRE(Pbox::readJpegSize(image->bytes()) == Pbox::Size{3000, 2000});
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

TEST_CASE("shutting down the camera stops its frame loop", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    {
        Pbox::FakeCamera camera{manual.runtime(), {.frame_interval = 100ms}};
        manual.executor.advanceBy(250ms);
        Pbox::Testing::drive(manual.executor, camera.shutdown());
    }
    REQUIRE(manual.executor.pendingTimers() == 0);
    REQUIRE(manual.executor.runReady() == 0);
}

TEST_CASE("the fake camera streams on real threads and shuts down cleanly", "[fakecamera]")
{
    Pbox::AsioExecutor core{"test-core"};
    Pbox::AsioExecutor workers{"test-workers", 2};
    std::atomic_int frames{0};
    {
        Pbox::FakeCamera camera{{.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}},
                                {.live_view_size = {320, 240}, .frame_interval = 10ms}};
        camera.setLiveViewSink([&](Pbox::PooledFrame) { ++frames; });
        std::this_thread::sleep_for(200ms);
        stdexec::sync_wait(camera.shutdown());
    }
    REQUIRE(frames > 5);
}
