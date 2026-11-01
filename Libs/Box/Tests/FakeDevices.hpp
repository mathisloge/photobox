// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Box/BoxController.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <Pbox/Testing/TestBuzzer.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <Pbox/Testing/TestPrinter.hpp>
#include <Pbox/Testing/TestShare.hpp>
#include <Pbox/Testing/TestStorage.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>

namespace Pbox::Testing
{
/// Hands out test devices instead of real ones, and remembers where each set was built.
struct FakeDevices
{
    struct Built
    {
        std::filesystem::path event_folder;
        std::string event_id;
        TestPrinter *printer{nullptr};
        TestStorage *storage{nullptr};
        TestShare *share{nullptr};
    };

    BuiltDevices build(const DeviceContext &context)
    {
        BuiltDevices devices;
        auto printer = std::make_unique<TestPrinter>();
        auto storage = std::make_unique<TestStorage>();
        auto share = std::make_unique<TestShare>();
        built.push_back({.event_folder = context.event_folder,
                         .event_id = context.event_id,
                         .printer = printer.get(),
                         .storage = storage.get(),
                         .share = share.get()});
        devices.printer = std::move(printer);
        devices.storage = std::move(storage);
        devices.share = std::move(share);
        devices.wifi_join = wifi_join;
        devices.left_out = left_out;
        return devices;
    }

    std::vector<Built> built;
    /// What the next sets report.
    std::string wifi_join{"WIFI:T:nopass;S:Photobox;;"};
    std::vector<DeviceStatus> left_out;
};

/**
 * A controller on a settings folder of its own, with fake devices and manual executors.
 *
 * Everything runs on the test's thread when settle() or advance() asks for it,
 * and the controller is always shut down, so a failing check never ends in terminate.
 */
struct ControllerRig
{
    explicit ControllerRig(std::function<void(const std::filesystem::path &)> prepare_folder = {})
        : controller{options(std::move(prepare_folder))}
    {
        settle();
    }
    ControllerRig(const ControllerRig &) = delete;
    ControllerRig &operator=(const ControllerRig &) = delete;
    ControllerRig(ControllerRig &&) = delete;
    ControllerRig &operator=(ControllerRig &&) = delete;
    ~ControllerRig()
    {
        shutDown();
    }

    /// Shuts the controller down once, running the executors and the clock until it is done.
    void shutDown()
    {
        if (std::exchange(shut_down, true))
        {
            return;
        }
        exec::async_scope scope;
        bool done{false};
        scope.spawn(controller.shutdown() | stdexec::then([&]() noexcept { done = true; }));
        while (not done)
        {
            if (settle() == 0)
            {
                manual.executor.advanceBy(std::chrono::seconds{1});
            }
        }
        stdexec::sync_wait(scope.on_empty());
    }

    BoxControllerOptions options(std::function<void(const std::filesystem::path &)> prepare_folder)
    {
        if (prepare_folder)
        {
            prepare_folder(dir.path());
        }
        return {.data_folder = dir.path(),
                .runtime = manual.runtime(),
                .settings_thread = ExecutorScheduler{settings},
                .printer_thread = ExecutorScheduler{devices_thread},
                .storage_thread = ExecutorScheduler{devices_thread},
                .camera = camera,
                .build_devices = [this](const DeviceContext &context) { return fakes.build(context); },
                .wall_clock = [] { return std::chrono::sys_days{std::chrono::year{2026} / 11 / 14}; }};
    }

    /// Runs everything that is ready on every executor, and says how much ran.
    std::size_t settle()
    {
        std::size_t total{0};
        for (std::size_t ran = 1; ran > 0;)
        {
            ran = settings.runReady() + manual.executor.runReady() + devices_thread.runReady();
            total += ran;
        }
        return total;
    }

    void advance(std::chrono::milliseconds duration)
    {
        manual.executor.advanceBy(duration);
        settle();
    }

    /// Starts a change and keeps its result once it arrives.
    struct Result
    {
        explicit Result(ControllerRig &rig)
            : rig{rig}
        {}
        Result(const Result &) = delete;
        Result &operator=(const Result &) = delete;
        Result(Result &&) = delete;
        Result &operator=(Result &&) = delete;
        // A failed check may leave the change waiting, and only a shutdown ends it then.
        ~Result()
        {
            if (not problems.has_value())
            {
                rig.shutDown();
            }
            stdexec::sync_wait(scope.on_empty());
        }

        ControllerRig &rig;
        std::optional<std::vector<SettingsProblem>> problems;
        exec::async_scope scope;
    };

    void start(Result &result, ApplySender change)
    {
        result.scope.spawn(std::move(change) | stdexec::then([&result](std::vector<SettingsProblem> problems) noexcept {
                               result.problems = std::move(problems);
                           }) |
                           stdexec::upon_error([](std::exception_ptr) noexcept {}) |
                           stdexec::upon_stopped([]() noexcept {}));
        settle();
    }

    /// A change that completes once everything settled.
    std::vector<SettingsProblem> apply(ApplySender change)
    {
        Result result{*this};
        start(result, std::move(change));
        REQUIRE(result.problems.has_value());
        return *result.problems;
    }

    TempDir dir;
    ManualRuntime manual;
    ManualExecutor settings;
    ManualExecutor devices_thread;
    TestCamera camera;
    FakeDevices fakes;
    BoxController controller;
    bool shut_down{false};
};
} // namespace Pbox::Testing
