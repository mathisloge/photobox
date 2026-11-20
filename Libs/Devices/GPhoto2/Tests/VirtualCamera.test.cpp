// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Devices/GPhoto2/Device.hpp>
#include <Pbox/Devices/GPhoto2/GPhoto2Camera.hpp>
#include <Pbox/Devices/GPhoto2/SettingNames.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/when_any.hpp>

using namespace std::chrono_literals;

// These tests run the real libgphoto2 and its ptp2 driver against the virtual
// camera that libgphoto2 ships for testing. CTest points libgphoto2 at a build
// that only contains that virtual camera, so no real camera can be picked up.
namespace
{
// The virtual camera serves the JPEGs it finds in VCAMERADIR, so every test
// gets a fresh folder with one known photo in it.
class CameraFolder
{
  public:
    CameraFolder()
    {
        std::string pattern = (std::filesystem::temp_directory_path() / "pbox-vcamera-XXXXXX").string();
        // mkdtemp picks a name no other test run can be using.
        REQUIRE(mkdtemp(pattern.data()) != nullptr);
        path_ = pattern;
        const auto jpeg = Pbox::encodeJpeg(Pbox::makeTestPattern({1200, 800}, 9).view());
        std::ofstream file{path_ / "photo.jpg", std::ios::binary};
        file.write(reinterpret_cast<const char *>(jpeg.bytes().data()),
                   static_cast<std::streamsize>(jpeg.bytes().size()));
        setenv("VCAMERADIR", path_.c_str(), 1);
    }
    CameraFolder(const CameraFolder &) = delete;
    CameraFolder &operator=(const CameraFolder &) = delete;
    CameraFolder(CameraFolder &&) = delete;
    CameraFolder &operator=(CameraFolder &&) = delete;
    ~CameraFolder()
    {
        unsetenv("VCAMERADIR");
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

  private:
    std::filesystem::path path_;
};

std::unique_ptr<Pbox::GPhoto2::Device> connectVirtualCamera()
{
    auto device = Pbox::GPhoto2::makeLibGPhoto2Factory()->connect();
    REQUIRE(device != nullptr);
    return device;
}

// The async camera on real threads, the way the app runs it.
struct AsyncCamera
{
    AsyncCamera()
    {
        camera.setHealthObserver([this](Pbox::DeviceHealth now) { health = now; });
    }
    AsyncCamera(const AsyncCamera &) = delete;
    AsyncCamera &operator=(const AsyncCamera &) = delete;
    AsyncCamera(AsyncCamera &&) = delete;
    AsyncCamera &operator=(AsyncCamera &&) = delete;
    ~AsyncCamera()
    {
        stdexec::sync_wait(camera.shutdown());
    }

    bool waitUntilOk() const
    {
        const auto start = Pbox::Clock::now();
        while (health != Pbox::DeviceHealth::Ok and Pbox::Clock::now() - start < 10s)
        {
            std::this_thread::sleep_for(10ms);
        }
        return health == Pbox::DeviceHealth::Ok;
    }

    Pbox::AsioExecutor camera_thread{"test-camera"};
    Pbox::AsioExecutor core{"test-core"};
    Pbox::AsioExecutor workers{"test-workers", 2};
    Pbox::ExecutorScheduler core_scheduler{core};
    Pbox::GPhoto2Camera camera{Pbox::ExecutorScheduler{camera_thread},
                               {.core = core_scheduler, .workers = Pbox::ExecutorScheduler{workers}},
                               Pbox::GPhoto2::makeLibGPhoto2Factory()};
    std::atomic<Pbox::DeviceHealth> health{Pbox::DeviceHealth::Connecting};
};

std::optional<std::string> firstKnownName(Pbox::GPhoto2::Device &device, std::string_view setting_id)
{
    for (const auto name : Pbox::GPhoto2::namesFor(setting_id))
    {
        if (device.readWidget(name).has_value())
        {
            return std::string{name};
        }
    }
    return std::nullopt;
}
} // namespace

TEST_CASE("the virtual camera is found and opened", "[vcamera]")
{
    const CameraFolder folder;
    const auto device = connectVirtualCamera();
    REQUIRE_FALSE(device->model().empty());
}

TEST_CASE("a capture returns the JPEG from the camera folder", "[vcamera]")
{
    const CameraFolder folder;
    const auto device = connectVirtualCamera();
    const auto photo = device->capturePhoto();
    REQUIRE(Pbox::readJpegSize(photo.jpeg.bytes()) == Pbox::Size{1200, 800});
}

TEST_CASE("the virtual camera has no live view", "[vcamera]")
{
    const CameraFolder folder;
    const auto device = connectVirtualCamera();
    REQUIRE_THROWS_AS(device->capturePreview(), Pbox::GPhoto2::Error);
}

TEST_CASE("aperture is found under its PTP name", "[vcamera]")
{
    const CameraFolder folder;
    const auto device = connectVirtualCamera();
    REQUIRE_FALSE(device->readWidget("aperture").has_value());
    REQUIRE(firstKnownName(*device, "aperture") == "f-number");
    const auto aperture = device->readWidget("f-number");
    REQUIRE(aperture->kind == Pbox::SettingKind::Choice);
    REQUIRE(aperture->choices.size() >= 2);
}

TEST_CASE("changing the aperture sticks", "[vcamera]")
{
    const CameraFolder folder;
    const auto device = connectVirtualCamera();
    const auto choices = device->readWidget("f-number")->choices;
    device->writeWidget("f-number", choices.at(1));
    REQUIRE(device->readWidget("f-number")->value == choices.at(1));
}

TEST_CASE("shutter speed and exposure compensation are readable", "[vcamera]")
{
    const CameraFolder folder;
    const auto device = connectVirtualCamera();
    REQUIRE(firstKnownName(*device, "shutterspeed").has_value());
    REQUIRE(firstKnownName(*device, "exposurecompensation").has_value());
}

TEST_CASE("an invalid aperture is rejected", "[vcamera]")
{
    const CameraFolder folder;
    const auto device = connectVirtualCamera();
    REQUIRE_THROWS_AS(device->writeWidget("f-number", "0.1"), std::invalid_argument);
}

TEST_CASE("the async camera connects to the virtual camera and takes a photo", "[vcamera]")
{
    const CameraFolder folder;
    AsyncCamera async;
    REQUIRE(async.waitUntilOk());

    // A hanging capture fails the test after a while instead of blocking the run.
    auto [photo] =
        stdexec::sync_wait(exec::when_any(async.camera.capture() | stdexec::then([](Pbox::CameraPhoto captured) {
                                              return std::optional{std::move(captured)};
                                          }),
                                          async.core_scheduler.schedule_after(10s) |
                                              stdexec::then([] { return std::optional<Pbox::CameraPhoto>{}; })))
            .value();
    REQUIRE(photo.has_value());
    REQUIRE(Pbox::readJpegSize(photo->jpeg.bytes()) == Pbox::Size{1200, 800});
}

TEST_CASE("curated settings read from the virtual camera", "[vcamera]")
{
    const CameraFolder folder;
    AsyncCamera async;
    REQUIRE(async.waitUntilOk());
    auto [settings] = stdexec::sync_wait(async.camera.readSettings()).value();
    const auto has = [&](std::string_view id) { return std::ranges::contains(settings, id, &Pbox::CameraSetting::id); };
    REQUIRE(has("aperture"));
    REQUIRE(has("shutterspeed"));
    REQUIRE(has("exposurecompensation"));
    REQUIRE_FALSE(has("focusmode"));
}
