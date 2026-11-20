// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <deque>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <Pbox/Devices/GPhoto2/GPhoto2Camera.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <exec/async_scope.hpp>
#include "FakeDevice.hpp"

namespace Pbox::Testing
{
using Next = FakeFactory::Next;

inline Pbox::EncodedImage jpeg(Pbox::Size size, std::uint32_t seed = 1)
{
    return Pbox::encodeJpeg(Pbox::makeTestPattern(size, seed).view());
}

/// What a Canon answers while it is still busy, for example right after live view.
inline std::exception_ptr busy()
{
    return std::make_exception_ptr(Pbox::GPhoto2::Error{"I/O in progress", Pbox::GPhoto2::Error::kBusy});
}

/// What a Canon answers when autofocus finds nothing to focus on. The camera stays usable.
inline std::exception_ptr focusFailed()
{
    return std::make_exception_ptr(Pbox::GPhoto2::Error{"Canon EOS Auto-Focus failed, could not capture.", -1});
}

/// An I/O error, which means the camera is gone.
inline std::exception_ptr broken()
{
    return std::make_exception_ptr(Pbox::GPhoto2::Error{"I/O problem", -7});
}

// One camera on a manual executor, with everything a test wants to look at.
struct Rig
{
    explicit Rig(std::deque<Next> plan = {}, Pbox::GPhoto2CameraOptions options = {})
        : factory_plan{std::move(plan)}
        , camera{Pbox::ExecutorScheduler{manual.executor},
                 manual.runtime(),
                 std::make_unique<FakeFactory>(script, factory_plan),
                 options}
    {
        camera.setHealthObserver([this](DeviceHealth health) {
            health_log.push_back(health);
            events.push_back(health == DeviceHealth::Ok ? "ok" : "lost");
        });
    }
    Rig(const Rig &) = delete;
    Rig &operator=(const Rig &) = delete;
    Rig(Rig &&) = delete;
    Rig &operator=(Rig &&) = delete;

    ~Rig()
    {
        shutdown();
    }

    /// Shuts the camera down once, so a test can check what shutdown left behind.
    void shutdown()
    {
        if (not shut_down)
        {
            shut_down = true;
            drive(manual.executor, camera.shutdown());
        }
    }

    void capture()
    {
        scope.spawn(camera.capture() | stdexec::then([this](Pbox::CameraPhoto captured) {
                        photo = std::move(captured.jpeg);
                        events.emplace_back("photo");
                    }) |
                    stdexec::upon_error([this](std::exception_ptr) noexcept {
                        failed = true;
                        events.emplace_back("failed");
                    }) |
                    stdexec::upon_stopped([this]() noexcept { stopped = true; }));
    }

    std::shared_ptr<FakeCameraScript> script{std::make_shared<FakeCameraScript>()};
    std::deque<Next> factory_plan;
    Pbox::Testing::ManualRuntime manual;
    Pbox::GPhoto2Camera camera;
    exec::async_scope scope;
    std::vector<DeviceHealth> health_log;
    std::vector<std::string> events;
    std::optional<Pbox::EncodedImage> photo;
    bool failed{false};
    bool stopped{false};
    bool shut_down{false};
};
} // namespace Pbox::Testing
