// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <atomic>
#include <chrono>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Devices/GPhoto2/GPhoto2Camera.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>
#include <exec/when_any.hpp>
#include "CameraRig.hpp"

using namespace std::chrono_literals;
using Pbox::DeviceHealth;
using Pbox::Testing::broken;
using Pbox::Testing::busy;
using Pbox::Testing::FakeFactory;
using Pbox::Testing::focusFailed;
using Pbox::Testing::jpeg;
using Pbox::Testing::Next;
using Pbox::Testing::Rig;

TEST_CASE("connecting reports Connecting and then Ok", "[gphoto2camera]")
{
    Rig rig;
    rig.manual.executor.runReady();
    REQUIRE(rig.health_log == std::vector{DeviceHealth::Connecting, DeviceHealth::Ok});
    REQUIRE(rig.script->connects == 1);
}

TEST_CASE("without a camera it retries every reconnect interval", "[gphoto2camera]")
{
    Rig rig{{Next::NoCamera, Next::NoCamera, Next::NoCamera}};
    rig.manual.executor.advanceBy(3s);
    REQUIRE(rig.script->connects == 4);
    REQUIRE(rig.health_log.back() == DeviceHealth::Ok);
}

TEST_CASE("a camera that keeps failing to open stays in error", "[gphoto2camera]")
{
    Rig rig{{Next::Fail, Next::Fail}};
    rig.manual.executor.advanceBy(1500ms);
    REQUIRE(rig.script->connects == 2);
    REQUIRE(rig.health_log == std::vector{DeviceHealth::Connecting, DeviceHealth::Error});
}

TEST_CASE("an unplugged camera after an error reports connecting", "[gphoto2camera]")
{
    Rig rig{{Next::Fail, Next::NoCamera}};
    rig.manual.executor.advanceBy(1500ms);
    REQUIRE(rig.health_log == std::vector{DeviceHealth::Connecting, DeviceHealth::Error, DeviceHealth::Connecting});
}

TEST_CASE("a camera that fails to open reports an error and retries", "[gphoto2camera]")
{
    Rig rig{{Next::Fail}};
    rig.manual.executor.runReady();
    REQUIRE(rig.health_log.back() == DeviceHealth::Error);
    rig.manual.executor.advanceBy(1s);
    REQUIRE(rig.health_log.back() == DeviceHealth::Ok);
}

TEST_CASE("live view frames are decoded into the pool and delivered", "[gphoto2camera]")
{
    Rig rig;
    rig.script->steady_preview = jpeg({1024, 680});
    std::vector<Pbox::Size> sizes;
    rig.camera.setLiveViewSink([&](Pbox::PooledFrame frame) { sizes.push_back(frame.size()); });
    rig.manual.executor.advanceBy(200ms);
    REQUIRE(sizes.size() >= 3);
    REQUIRE(sizes.front() == Pbox::Size{1024, 680});
}

TEST_CASE("an oversized preview is skipped", "[gphoto2camera]")
{
    Rig rig{{}, {.live_view_max = {640, 480}}};
    rig.script->previews.emplace_back(jpeg({5200, 3600}));
    rig.script->steady_preview = jpeg({1024, 680});
    std::vector<Pbox::Size> sizes;
    rig.camera.setLiveViewSink([&](Pbox::PooledFrame frame) { sizes.push_back(frame.size()); });
    rig.manual.executor.advanceBy(100ms);
    REQUIRE_FALSE(sizes.empty());
    // TurboJPEG scales by 5/8 here, which is the largest step that fits the pool.
    REQUIRE(sizes.front() == Pbox::Size{640, 425});
    REQUIRE(rig.script->preview_calls >= 2);
}

TEST_CASE("a capture takes priority over the next preview", "[gphoto2camera]")
{
    Rig rig;
    rig.script->steady_preview = jpeg({1024, 680});
    rig.script->captures.emplace_back(jpeg({3000, 2000}));
    rig.camera.setLiveViewSink([&](Pbox::PooledFrame) { rig.events.emplace_back("frame"); });
    rig.manual.executor.advanceBy(100ms);
    rig.events.clear();
    rig.capture();
    // The capture waits for the live view pause to end, then goes before the next preview.
    rig.manual.executor.advanceBy(40ms);
    REQUIRE(rig.photo.has_value());
    REQUIRE_FALSE(rig.events.empty());
    REQUIRE(rig.events.front() == "photo");
}

TEST_CASE("a capture requested while disconnected waits for the camera", "[gphoto2camera]")
{
    Rig rig{{Next::NoCamera}};
    rig.script->captures.emplace_back(jpeg({3000, 2000}));
    rig.capture();
    rig.manual.executor.runReady();
    REQUIRE_FALSE(rig.photo.has_value());
    rig.manual.executor.advanceBy(1s);
    REQUIRE(rig.photo.has_value());
    REQUIRE(Pbox::readJpegSize(rig.photo->bytes()) == Pbox::Size{3000, 2000});
}

TEST_CASE("repeated preview failures reconnect", "[gphoto2camera]")
{
    Rig rig;
    for (int i = 0; i < 5; ++i)
    {
        rig.script->previews.emplace_back(broken());
    }
    rig.script->steady_preview = jpeg({1024, 680});
    rig.camera.setLiveViewSink([](Pbox::PooledFrame) {});
    rig.manual.executor.advanceBy(1s);
    REQUIRE(std::ranges::count(rig.health_log, DeviceHealth::Connecting) >= 2);
    REQUIRE(rig.script->connects == 2);
}

TEST_CASE("a failed capture reports the camera loss before the error", "[gphoto2camera]")
{
    Rig rig;
    rig.manual.executor.runReady();
    rig.script->captures.emplace_back(broken());
    rig.events.clear();
    rig.capture();
    rig.manual.executor.advanceBy(40ms);
    REQUIRE(rig.failed);
    REQUIRE(rig.events.size() >= 2);
    REQUIRE(rig.events[0] == "lost");
    REQUIRE(rig.events[1] == "failed");
    rig.manual.executor.advanceBy(1s);
    REQUIRE(rig.script->connects == 2);
    REQUIRE(rig.health_log.back() == DeviceHealth::Ok);
}

TEST_CASE("a busy camera is asked again until it takes the photo", "[gphoto2camera]")
{
    Rig rig;
    rig.manual.executor.runReady();
    rig.script->captures.emplace_back(busy());
    rig.script->captures.emplace_back(busy());
    rig.script->captures.emplace_back(jpeg({3000, 2000}));
    rig.capture();
    rig.manual.executor.advanceBy(1s);
    REQUIRE(rig.photo.has_value());
    REQUIRE(rig.script->capture_calls == 3);
    REQUIRE(rig.health_log.back() == DeviceHealth::Ok);
    REQUIRE(rig.script->connects == 1);
}

TEST_CASE("a camera that stays busy fails the capture but stays connected", "[gphoto2camera]")
{
    Rig rig;
    rig.manual.executor.runReady();
    for (int i = 0; i < 20; ++i)
    {
        rig.script->captures.emplace_back(busy());
    }
    rig.capture();
    rig.manual.executor.advanceBy(2s);
    REQUIRE_FALSE(rig.failed);
    REQUIRE_FALSE(rig.photo.has_value());
    rig.manual.executor.advanceBy(2s);
    REQUIRE(rig.failed);
    REQUIRE(rig.health_log.back() == DeviceHealth::Ok);
    REQUIRE(rig.script->connects == 1);
}

TEST_CASE("a stopped capture leaves the queue", "[gphoto2camera]")
{
    Rig rig{{Next::NoCamera}};
    rig.script->captures.emplace_back(jpeg({3000, 2000}));
    rig.capture();
    rig.manual.executor.runReady();
    rig.scope.request_stop();
    rig.manual.executor.runReady();
    REQUIRE(rig.stopped);
    rig.manual.executor.advanceBy(1s);
    REQUIRE(rig.script->capture_calls == 0);
}

TEST_CASE("a capture whose stop was requested before it started completes stopped", "[gphoto2camera]")
{
    Rig rig;
    rig.manual.executor.runReady();
    rig.script->captures.emplace_back(jpeg({3000, 2000}));
    stdexec::inplace_stop_source stop;
    stop.request_stop();
    bool was_stopped{false};
    rig.scope.spawn(stdexec::write_env(rig.camera.capture(), stdexec::prop{stdexec::get_stop_token, stop.get_token()}) |
                    stdexec::then([](Pbox::EncodedImage) {}) |
                    stdexec::upon_stopped([&]() noexcept { was_stopped = true; }));
    REQUIRE(was_stopped);
    rig.manual.executor.advanceBy(1s);
    REQUIRE(rig.script->capture_calls == 0);
}

TEST_CASE("stopping a capture that is already running completes at once", "[gphoto2camera]")
{
    Pbox::AsioExecutor camera_thread{"test-camera"};
    Pbox::AsioExecutor core{"test-core"};
    Pbox::AsioExecutor workers{"test-workers", 2};
    auto script = std::make_shared<Pbox::Testing::FakeCameraScript>();
    script->block_capture = true;
    script->captures.emplace_back(jpeg({300, 200}));
    script->captures.emplace_back(jpeg({300, 200}, 2));
    const Pbox::ExecutorScheduler core_scheduler{core};
    Pbox::GPhoto2Camera camera{Pbox::ExecutorScheduler{camera_thread},
                               {.core = core_scheduler, .workers = Pbox::ExecutorScheduler{workers}},
                               std::make_unique<FakeFactory>(script, std::deque<Next>{})};
    camera.setHealthObserver([](DeviceHealth) {});

    stdexec::inplace_stop_source stop;
    std::atomic_bool done{false};
    std::atomic_bool was_stopped{false};
    exec::async_scope scope;
    // A failed check must still release the device and shut down, or the camera's destructor ends the whole run.
    struct CleanUp
    {
        Pbox::Testing::FakeCameraScript &script;
        exec::async_scope &scope;
        Pbox::GPhoto2Camera &camera;
        ~CleanUp()
        {
            {
                const std::scoped_lock lock{script.mutex};
                script.block_capture = false;
            }
            script.capture_released.notify_all();
            stdexec::sync_wait(scope.on_empty());
            stdexec::sync_wait(camera.shutdown());
        }
    } clean_up{*script, scope, camera};
    scope.spawn(stdexec::write_env(camera.capture(), stdexec::prop{stdexec::get_stop_token, stop.get_token()}) |
                stdexec::then([&](Pbox::EncodedImage) { done = true; }) |
                stdexec::upon_error([&](std::exception_ptr) noexcept { done = true; }) |
                stdexec::upon_stopped([&]() noexcept {
                    was_stopped = true;
                    done = true;
                }));
    {
        std::unique_lock lock{script->mutex};
        REQUIRE(script->capture_started.wait_for(lock, 5s, [&] { return script->capture_entered; }));
    }
    const auto stop_requested = Pbox::Clock::now();
    stop.request_stop();
    while (not done and Pbox::Clock::now() - stop_requested < 2s)
    {
        std::this_thread::sleep_for(5ms);
    }
    REQUIRE(was_stopped);
    // The device call is still running. Releasing it must drop that photo and keep the camera usable.
    {
        const std::scoped_lock lock{script->mutex};
        script->block_capture = false;
    }
    script->capture_released.notify_all();
    auto [second] = stdexec::sync_wait(exec::when_any(camera.capture() | stdexec::then([](Pbox::EncodedImage image) {
                                                          return std::optional{std::move(image)};
                                                      }),
                                                      core_scheduler.schedule_after(5s) | stdexec::then([] {
                                                          return std::optional<Pbox::EncodedImage>{};
                                                      })))
                        .value();
    REQUIRE(second.has_value());
    const auto expected = jpeg({300, 200}, 2);
    REQUIRE(std::ranges::equal(second->bytes(), expected.bytes()));
}

TEST_CASE("shutdown closes the device and stops all timers", "[gphoto2camera]")
{
    std::shared_ptr<Pbox::Testing::FakeCameraScript> script;
    {
        Rig rig{{Next::Device}};
        script = rig.script;
        rig.manual.executor.runReady();
        rig.camera.setLiveViewSink([](Pbox::PooledFrame) {});
        rig.shutdown();
        REQUIRE(rig.manual.executor.pendingTimers() == 0);
    }
    REQUIRE(script->devices_destroyed == 1);
}

TEST_CASE("a shutdown during a blocking capture starts no further device call", "[gphoto2camera]")
{
    Pbox::AsioExecutor camera_thread{"test-camera"};
    Pbox::AsioExecutor core{"test-core"};
    Pbox::AsioExecutor workers{"test-workers", 2};
    auto script = std::make_shared<Pbox::Testing::FakeCameraScript>();
    script->block_capture = true;
    script->captures.emplace_back(jpeg({300, 200}));
    script->captures.emplace_back(jpeg({300, 200}, 2));
    Pbox::GPhoto2Camera camera{Pbox::ExecutorScheduler{camera_thread},
                               {.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}},
                               std::make_unique<FakeFactory>(script, std::deque<Next>{})};
    camera.setHealthObserver([](DeviceHealth) {});
    exec::async_scope scope;
    // Both are queued before the first reaches the device, so the loop would take the second one next.
    for (int i = 0; i < 2; ++i)
    {
        scope.spawn(camera.capture() | stdexec::then([](Pbox::EncodedImage) {}) |
                    stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    }
    {
        std::unique_lock lock{script->mutex};
        REQUIRE(script->capture_started.wait_for(lock, 5s, [&] { return script->capture_entered; }));
    }
    // The stop comes while the first capture blocks in the device.
    auto shutdown = camera.shutdown();
    {
        const std::scoped_lock lock{script->mutex};
        script->block_capture = false;
    }
    script->capture_released.notify_all();
    stdexec::sync_wait(std::move(shutdown));
    stdexec::sync_wait(scope.on_empty());
    const std::scoped_lock lock{script->mutex};
    REQUIRE(script->capture_calls == 1);
}

TEST_CASE("captures queued at shutdown complete stopped", "[gphoto2camera]")
{
    Rig rig{{Next::NoCamera, Next::NoCamera, Next::NoCamera}};
    rig.capture();
    rig.manual.executor.runReady();
    rig.shutdown();
    REQUIRE(rig.stopped);
}

TEST_CASE("the camera loop resumes on the camera thread after decoding on the workers", "[gphoto2camera][coroutine]")
{
    Pbox::Testing::ManualExecutor camera_thread;
    Pbox::Testing::ManualExecutor core;
    Pbox::Testing::ManualExecutor workers;
    auto script = std::make_shared<Pbox::Testing::FakeCameraScript>();
    script->steady_preview = jpeg({1024, 680});
    Pbox::GPhoto2Camera camera{Pbox::ExecutorScheduler{camera_thread},
                               {.core = Pbox::ExecutorScheduler{core}, .workers = Pbox::ExecutorScheduler{workers}},
                               std::make_unique<FakeFactory>(script, std::deque<Next>{})};
    camera.setHealthObserver([](DeviceHealth) {});
    int frames{0};
    camera.setLiveViewSink([&](Pbox::PooledFrame) { ++frames; });
    camera_thread.advanceBy(40ms);
    REQUIRE(script->preview_calls == 1);
    // The preview was taken on the camera thread and its decoding waits for the workers.
    REQUIRE(camera_thread.runReady() == 0);
    REQUIRE(workers.runReady() > 0);
    // The decode ran on the workers. Handing the frame to the sink belongs to the camera thread.
    REQUIRE(frames == 0);
    REQUIRE(camera_thread.runReady() > 0);
    REQUIRE(frames == 1);
    REQUIRE(core.runReady() == 0);
    Pbox::Testing::drive(camera_thread, camera.shutdown());
}

TEST_CASE("shutdown finishes even when its caller is already stopping", "[gphoto2camera]")
{
    Rig rig;
    rig.manual.executor.runReady();
    stdexec::inplace_stop_source stop;
    stop.request_stop();
    rig.shut_down = true;
    Pbox::Testing::drive(
        rig.manual.executor,
        stdexec::write_env(rig.camera.shutdown(), stdexec::prop{stdexec::get_stop_token, stop.get_token()}));
    REQUIRE(rig.script->devices_destroyed == 1);
}

TEST_CASE("a failed autofocus fails the photo but keeps the camera", "[gphoto2camera]")
{
    Rig rig;
    rig.manual.executor.runReady();
    rig.script->captures.emplace_back(focusFailed());
    rig.capture();
    rig.manual.executor.advanceBy(40ms);
    REQUIRE(rig.failed);
    REQUIRE(rig.health_log.back() == DeviceHealth::Ok);
    rig.manual.executor.advanceBy(2s);
    REQUIRE(rig.script->connects == 1);
}

TEST_CASE("live view errors that do not mean a lost camera never reconnect", "[gphoto2camera]")
{
    Rig rig;
    for (int i = 0; i < 20; ++i)
    {
        rig.script->previews.emplace_back(focusFailed());
    }
    rig.script->steady_preview = jpeg({1024, 680});
    rig.camera.setLiveViewSink([](Pbox::PooledFrame) {});
    rig.manual.executor.advanceBy(2s);
    REQUIRE(rig.script->connects == 1);
    REQUIRE(rig.health_log == std::vector{DeviceHealth::Connecting, DeviceHealth::Ok});
}
