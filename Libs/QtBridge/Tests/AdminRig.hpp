// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QCoreApplication>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string_view>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include "FakeDevices.hpp"

// The admin on a real controller with fake devices, shared by the admin's tests.
namespace Pbox::Testing
{
inline void writeText(const std::filesystem::path &file, std::string_view text)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream{file, std::ios::binary} << text;
}

// The admin on a real controller, with a clock the test moves by hand.
struct AdminRig
{
    explicit AdminRig(std::function<void(const std::filesystem::path &)> prepare_folder = {},
                      std::chrono::milliseconds idle_timeout = std::chrono::minutes{5},
                      bool with_camera_settings = true)
        : rig{std::move(prepare_folder), {}, with_camera_settings}
        , admin{rig.controller, [this] { return now; }, idle_timeout}
    {
        settle();
        // Most tests work in the menu. Those with a PIN unlock it themselves.
        if (not admin.pinSet())
        {
            admin.unlock(QString{});
        }
    }
    AdminRig(const AdminRig &) = delete;
    AdminRig &operator=(const AdminRig &) = delete;
    AdminRig(AdminRig &&) = delete;
    AdminRig &operator=(AdminRig &&) = delete;
    // The controller goes first, as in the app, so a change the admin still waits for completes.
    ~AdminRig()
    {
        rig.shutDown();
        QCoreApplication::processEvents();
    }

    /// Guests start sessions while the menu is locked, so the menu locks for the start and opens again.
    void startGuestSession()
    {
        admin.lock();
        rig.controller.photobox().startSession("single");
        settle();
        admin.unlock(QString{});
    }

    /// Takes the session's photo and lets its presentation run out, so a change that waits for it goes on.
    void finishGuestSession()
    {
        rig.advance(rig.controller.snapshot().event.countdown);
        rig.camera.completeCapture(encodeJpeg(makeTestPattern({600, 400}, 1).view()));
        settle();
        rig.advance(std::chrono::seconds{60});
        settle();
    }

    void settle()
    {
        for (int turn = 0; turn < 10; ++turn)
        {
            rig.settle();
            QCoreApplication::processEvents();
        }
    }

    ControllerRig rig;
    std::chrono::steady_clock::time_point now{};
    Pbox::Ui::AdminViewModel admin;
};

inline void withPin(const std::filesystem::path &root)
{
    writeText(root / "box.json", R"({"admin_pin": "2468"})");
}
} // namespace Pbox::Testing
