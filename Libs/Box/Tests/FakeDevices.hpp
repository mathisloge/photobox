// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstdio>
#include <deque>
#include <exception>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Box/BoxController.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <Pbox/Testing/TestBuzzer.hpp>
#include <Pbox/Testing/TestCamera.hpp>
#include <Pbox/Testing/TestCameraSettings.hpp>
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
    class RecordingStorage;

    struct Built
    {
        std::filesystem::path event_folder;
        std::string event_id;
        std::filesystem::path data_folder;
        /// Null when the set was built without a printer.
        TestPrinter *printer{nullptr};
        /// Only valid while this set is live, because a replaced set's storage is destroyed with it.
        RecordingStorage *storage{nullptr};
        TestShare *share{nullptr};
        std::vector<TestBuzzer *> buzzers{};
        bool storage_shut_down{false};
        /// Kept here, because the storage itself is gone once its set was replaced.
        bool storage_held_channel_at_shutdown{false};
    };

    /// A storage that says when it was shut down, and whether another one ran on its folder at the same time.
    class RecordingStorage final : public PhotoStorage
    {
      public:
        RecordingStorage(FakeDevices &fakes, Built &built)
            : fakes_{fakes}
            , built_{built}
        {
            if (fakes_.live_storages[built_.event_folder]++ > 0)
            {
                fakes_.overlapped = true;
            }
            inner_.setWarnings(fakes_.storage_warnings);
        }
        RecordingStorage(const RecordingStorage &) = delete;
        RecordingStorage &operator=(const RecordingStorage &) = delete;
        RecordingStorage(RecordingStorage &&) = delete;
        RecordingStorage &operator=(RecordingStorage &&) = delete;
        ~RecordingStorage() override
        {
            --fakes_.live_storages[built_.event_folder];
        }

        KeepSender keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name) override
        {
            return inner_.keep(std::move(image), std::move(raw), std::move(name));
        }

        void resend(std::string target_id) override
        {
            fakes_.resent.push_back(std::move(target_id));
        }

        ShutdownSender shutdown() override
        {
            built_.storage_shut_down = true;
            built_.storage_held_channel_at_shutdown = inner_.hasWarningChannel();
            return inner_.shutdown();
        }

        std::map<std::string, std::size_t> backlog() const override
        {
            return fakes_.backlog;
        }

        bool savesFailing() const override
        {
            return fakes_.saves_failing;
        }

        WarningChannel useWarningChannel(WarningChannel channel) override
        {
            return inner_.useWarningChannel(std::move(channel));
        }

        /// What the storage warns about from now on. Its channel hears of it at once.
        void setWarnings(std::vector<GuestWarning> warnings)
        {
            inner_.setWarnings(std::move(warnings));
        }

        bool hasWarningChannel() const
        {
            return inner_.hasWarningChannel();
        }

      private:
        FakeDevices &fakes_;
        Built &built_;
        TestStorage inner_;
    };

    BuiltDevices build(const DeviceContext &context)
    {
        if (build_fails)
        {
            throw std::runtime_error{"the devices could not be built"};
        }
        auto &record = built.emplace_back(Built{
            .event_folder = context.event_folder, .event_id = context.event_id, .data_folder = context.data_folder});
        BuiltDevices devices;
        if (with_printer)
        {
            auto printer = std::make_unique<TestPrinter>();
            record.printer = printer.get();
            devices.printer = std::move(printer);
        }
        auto storage = std::make_unique<RecordingStorage>(*this, record);
        record.storage = storage.get();
        devices.storage = std::move(storage);
        auto share = std::make_unique<TestShare>();
        record.share = share.get();
        devices.share = std::move(share);
        for (const auto &id : buzzer_ids)
        {
            auto buzzer = std::make_unique<TestBuzzer>();
            record.buzzers.push_back(buzzer.get());
            devices.buzzers.emplace_back(id, std::move(buzzer));
        }
        devices.wifi_join = wifi_join;
        devices.left_out = left_out;
        return devices;
    }

    // A deque, so the storages' records stay where they are while more sets are built.
    std::deque<Built> built;
    std::map<std::filesystem::path, int> live_storages;
    /// Each set gets one test buzzer per id.
    std::vector<std::string> buzzer_ids;
    /// The targets any storage was asked to send everything to again.
    std::vector<std::string> resent;
    /// What every storage reports as waiting.
    std::map<std::string, std::size_t> backlog;
    /// What every storage says about its last save.
    bool saves_failing{false};
    /// True once two storages ran on one folder at the same time.
    bool overlapped{false};
    /// What the next sets report.
    std::string wifi_join{"WIFI:T:nopass;S:Photobox;;"};
    /// The printers the admin is offered, and the paper sizes of each by its name.
    std::vector<PrinterQueue> queues;
    /// Makes the next sets of devices fail to build.
    bool build_fails{false};
    /// Whether the next sets have a printer.
    bool with_printer{true};
    /// What the next sets' storages warn about from the start.
    std::vector<GuestWarning> storage_warnings;
    /// Makes the printer list fail, as when CUPS breaks off.
    bool printers_fail{false};
    std::map<std::string, std::vector<PaperSize>> paper;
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
    explicit ControllerRig(std::function<void(const std::filesystem::path &)> prepare_folder = {},
                           std::vector<std::string> buzzer_ids = {},
                           bool with_camera_settings = true)
        : controller{options(std::move(prepare_folder), std::move(buzzer_ids), with_camera_settings)}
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
        // A shutdown takes a few turns at most. Anything longer is a hang and ends the run.
        for (int turn = 0; not done; ++turn)
        {
            if (turn > 10'000)
            {
                std::fputs("ControllerRig: the shutdown is stuck\n", stderr);
                std::terminate();
            }
            if (settle() == 0)
            {
                manual.executor.advanceBy(std::chrono::seconds{1});
            }
        }
        stdexec::sync_wait(scope.on_empty());
        for (const auto &set : fakes.built)
        {
            CHECK(set.storage_shut_down);
        }
    }

    BoxControllerOptions options(std::function<void(const std::filesystem::path &)> prepare_folder,
                                 std::vector<std::string> buzzer_ids,
                                 bool with_camera_settings)
    {
        // Set before the controller builds its first devices.
        fakes.buzzer_ids = std::move(buzzer_ids);
        if (prepare_folder)
        {
            prepare_folder(dir.path());
        }
        return {
            .data_folder = dir.path(),
            .runtime = manual.runtime(),
            .settings_thread = ExecutorScheduler{settings},
            .printer_thread = ExecutorScheduler{devices_thread},
            .storage_thread = ExecutorScheduler{devices_thread},
            .camera = camera,
            .camera_settings = with_camera_settings ? &camera_settings : nullptr,
            .build_devices = [this](const DeviceContext &context) { return fakes.build(context); },
            .list_printers =
                [this] {
                    if (fakes.printers_fail)
                    {
                        throw std::runtime_error{"CUPS stopped answering"};
                    }
                    return fakes.queues;
                },
            .list_paper = [this](const std::string &destination) -> std::expected<std::vector<PaperSize>, std::string> {
                if (not fakes.paper.contains(destination))
                {
                    return std::unexpected(std::format("The printer '{}' cannot be reached", destination));
                }
                return fakes.paper.at(destination);
            },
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
    TestCameraSettings camera_settings;
    FakeDevices fakes;
    BoxController controller;
    bool shut_down{false};
};
} // namespace Pbox::Testing
