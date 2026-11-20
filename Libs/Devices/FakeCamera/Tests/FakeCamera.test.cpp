// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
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
    std::vector<Pbox::Size> sizes;
    camera.setLiveViewSink([&](Pbox::PooledFrame frame) { sizes.push_back(frame.size()); });
    manual.executor.advanceBy(1s);
    REQUIRE(sizes.size() >= 9);
    REQUIRE(sizes.size() <= 11);
    REQUIRE(std::ranges::all_of(sizes, [](Pbox::Size size) { return size == Pbox::Size{1280, 720}; }));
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
    Pbox::Testing::drive(manual.executor, camera.capture() | stdexec::then([&](Pbox::CameraPhoto captured) {
                                              image = std::move(captured.jpeg);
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
        std::this_thread::sleep_for(300ms);
        stdexec::sync_wait(camera.shutdown());
    }
    REQUIRE(frames >= 3);
}

TEST_CASE("a sink may clear itself while it runs", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime(), {.frame_interval = 100ms}};
    int frames{0};
    camera.setLiveViewSink([&](Pbox::PooledFrame) {
        ++frames;
        camera.setLiveViewSink({});
    });
    manual.executor.advanceBy(1s);
    REQUIRE(frames == 1);
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

TEST_CASE("frames keep their interval even when drawing takes time", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime(), {.frame_interval = 100ms}};
    std::vector<Pbox::Clock::time_point> arrivals;
    camera.setLiveViewSink([&](Pbox::PooledFrame) { arrivals.push_back(manual.executor.now()); });
    manual.executor.advanceBy(1s);
    REQUIRE(arrivals.size() >= 2);
    for (std::size_t i = 1; i < arrivals.size(); ++i)
    {
        REQUIRE(arrivals[i] - arrivals[i - 1] == 100ms);
    }
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

namespace
{
std::vector<Pbox::CameraSetting> readAll(Pbox::Testing::ManualExecutor &executor, Pbox::FakeCamera &camera)
{
    std::vector<Pbox::CameraSetting> settings;
    Pbox::Testing::drive(executor, camera.readSettings() | stdexec::then([&](std::vector<Pbox::CameraSetting> read) {
                                       settings = std::move(read);
                                   }));
    return settings;
}

std::string valueOf(const std::vector<Pbox::CameraSetting> &settings, std::string_view id)
{
    const auto it = std::ranges::find(settings, id, &Pbox::CameraSetting::id);
    return it == settings.end() ? std::string{} : it->value;
}
} // namespace

TEST_CASE("the fake camera reports itself healthy", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime()};
    std::vector<Pbox::DeviceHealth> seen;
    camera.setHealthObserver([&](Pbox::DeviceHealth health) { seen.push_back(health); });
    manual.executor.runReady();
    REQUIRE(seen == std::vector{Pbox::DeviceHealth::Ok});
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

TEST_CASE("fake settings can be read and changed", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime()};
    const auto before = readAll(manual.executor, camera);
    REQUIRE(before.size() == 6);
    for (std::size_t i = 0; i < before.size(); ++i)
    {
        REQUIRE(before[i].id == Pbox::kCuratedSettings[i]);
    }
    REQUIRE(valueOf(before, "iso") == "Auto");
    REQUIRE(std::ranges::find(before, std::string_view{"autofocus"}, &Pbox::CameraSetting::id)->kind ==
            Pbox::SettingKind::Action);

    Pbox::Testing::drive(manual.executor, camera.applySetting("iso", "400"));
    REQUIRE(valueOf(readAll(manual.executor, camera), "iso") == "400");
    Pbox::Testing::drive(manual.executor, camera.focusNow());
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

TEST_CASE("invalid fake settings are rejected", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime()};
    REQUIRE_THROWS_AS(Pbox::Testing::drive(manual.executor, camera.applySetting("iso", "123")), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::Testing::drive(manual.executor, camera.applySetting("nope", "1")), std::invalid_argument);
    REQUIRE_THROWS_AS(Pbox::Testing::drive(manual.executor, camera.applySetting("autofocus", "1")),
                      std::invalid_argument);
    REQUIRE(valueOf(readAll(manual.executor, camera), "iso") == "Auto");
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}

TEST_CASE("desired settings apply to the fake camera", "[fakecamera]")
{
    Pbox::Testing::ManualRuntime manual;
    Pbox::FakeCamera camera{manual.runtime()};
    camera.setDesiredSettings({{"aperture", "8"}, {"nope", "1"}});
    REQUIRE(valueOf(readAll(manual.executor, camera), "aperture") == "8");
    Pbox::Testing::drive(manual.executor, camera.shutdown());
}
