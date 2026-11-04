// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <chrono>
#include <exception>
#include <expected>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <semaphore>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <Pbox/Box/AdminRequests.hpp>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>

using namespace std::chrono_literals;
namespace fs = std::filesystem;
using Pbox::ImportPlace;

namespace
{
void writeText(const fs::path &file, std::string_view text)
{
    fs::create_directories(file.parent_path());
    std::ofstream{file, std::ios::binary} << text;
}

Pbox::EventFonts::Register refusingBroken()
{
    return [](const fs::path &file) -> std::expected<std::string, std::string> {
        if (file.filename() == "broken.ttf")
        {
            return std::unexpected("this is no font");
        }
        return "family";
    };
}

Pbox::AdminRequestsOptions optionsOn(Pbox::Executor &settings)
{
    return {.settings_thread = Pbox::ExecutorScheduler{settings},
            .data_folder = {},
            .event_folder = [] { return fs::path{}; },
            .list_printers = [](std::stop_token) { return std::vector<Pbox::PrinterQueue>{}; },
            .list_paper = [](const std::string &, std::stop_token)
                -> std::expected<std::vector<Pbox::PaperSize>, std::string> { return std::vector<Pbox::PaperSize>{}; }};
}

template <class Value>
struct Answer
{
    std::optional<Value> value;
    bool stopped{false};
};

// Everything runs on the test's thread when runReady() asks for it, and the requests are always shut down.
struct RequestsRig
{
    RequestsRig()
        : requests{options(), fonts}
    {}
    RequestsRig(const RequestsRig &) = delete;
    RequestsRig &operator=(const RequestsRig &) = delete;
    RequestsRig(RequestsRig &&) = delete;
    RequestsRig &operator=(RequestsRig &&) = delete;
    ~RequestsRig()
    {
        auto done = requests.shutdown();
        settings.runReady();
        stdexec::sync_wait(std::move(done));
        stdexec::sync_wait(scope.on_empty());
    }

    Pbox::AdminRequestsOptions options()
    {
        auto result = optionsOn(settings);
        result.data_folder = data_folder;
        result.event_folder = [this] { return event_folder; };
        result.list_printers = [this](std::stop_token) {
            listed = true;
            return std::vector<Pbox::PrinterQueue>{};
        };
        return result;
    }

    template <class Value>
    std::shared_ptr<Answer<Value>> spawn(Pbox::RequestSender<Value> sender)
    {
        auto answer = std::make_shared<Answer<Value>>();
        scope.spawn(std::move(sender) |
                    stdexec::then([answer](Value value) noexcept { answer->value.emplace(std::move(value)); }) |
                    stdexec::upon_error([](std::exception_ptr) noexcept {}) |
                    stdexec::upon_stopped([answer]() noexcept { answer->stopped = true; }));
        return answer;
    }

    Pbox::Testing::TempDir dir;
    fs::path data_folder{dir.path() / "data"};
    fs::path event_folder{dir.path() / "events" / "fest"};
    Pbox::Testing::ManualExecutor settings;
    bool listed{false};
    Pbox::EventFonts fonts{refusingBroken()};
    Pbox::AdminRequests requests;
    exec::async_scope scope;
};
} // namespace

TEST_CASE("a listing runs on the settings thread", "[box][requests]")
{
    RequestsRig rig;
    auto answer = rig.spawn(rig.requests.printerQueues());
    REQUIRE_FALSE(rig.listed);
    rig.settings.runReady();
    REQUIRE(rig.listed);
    REQUIRE(answer->value.has_value());
}

TEST_CASE("a request after shutdown completes stopped and runs nothing", "[box][requests]")
{
    RequestsRig rig;
    stdexec::sync_wait(rig.requests.shutdown());
    auto answer = rig.spawn(rig.requests.printerQueues());
    rig.settings.runReady();
    REQUIRE(answer->stopped);
    REQUIRE_FALSE(rig.listed);
}

TEST_CASE("a request queued when the shutdown begins completes stopped", "[box][requests]")
{
    RequestsRig rig;
    auto answer = rig.spawn(rig.requests.printerQueues());
    auto done = rig.requests.shutdown();
    rig.settings.runReady();
    stdexec::sync_wait(std::move(done));
    REQUIRE(answer->stopped);
    REQUIRE_FALSE(rig.listed);
}

TEST_CASE("an unused instance can go without a shutdown", "[box][requests]")
{
    Pbox::Testing::ManualExecutor settings;
    Pbox::EventFonts fonts{refusingBroken()};
    {
        const Pbox::AdminRequests requests{optionsOn(settings), fonts};
    }
    // A controller whose constructor throws never reaches its shutdown, so this must not end the program.
    SUCCEED("the requests went away without a shutdown");
}

TEST_CASE("a second shutdown is harmless", "[box][requests]")
{
    RequestsRig rig;
    stdexec::sync_wait(rig.requests.shutdown());
    stdexec::sync_wait(rig.requests.shutdown());
    auto answer = rig.spawn(rig.requests.printerQueues());
    rig.settings.runReady();
    REQUIRE(answer->stopped);
}

// A real thread, because the listing has to be inside its function when the stop comes.
TEST_CASE("a shutdown ends a listing that waits", "[box][requests]")
{
    Pbox::AsioExecutor thread{"test-settings"};
    std::binary_semaphore started{0};
    std::atomic_bool saw_stop{false};
    auto options = optionsOn(thread);
    options.list_printers = [&](std::stop_token stop) {
        started.release();
        // Bounded, so a missing stop fails the check instead of hanging the run.
        for (int turn = 0; turn < 10'000 and not stop.stop_requested(); ++turn)
        {
            std::this_thread::sleep_for(1ms);
        }
        saw_stop = stop.stop_requested();
        return std::vector<Pbox::PrinterQueue>{};
    };
    Pbox::EventFonts fonts{refusingBroken()};
    Pbox::AdminRequests requests{std::move(options), fonts};
    exec::async_scope scope;
    scope.spawn(requests.printerQueues() | stdexec::then([](auto) noexcept {}) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    started.acquire();
    stdexec::sync_wait(requests.shutdown());
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(saw_stop);
    thread.stop();
}

TEST_CASE("a copy goes to the event that is current when it runs", "[box][requests]")
{
    RequestsRig rig;
    const auto source = rig.dir.path() / "stick" / "a.svg";
    writeText(source, "x");
    auto answer = rig.spawn(rig.requests.importFile(source, ImportPlace::Templates));
    rig.event_folder = rig.dir.path() / "events" / "other";
    rig.settings.runReady();
    REQUIRE(answer->value.has_value());
    REQUIRE(*answer->value == fs::path{"templates/a.svg"});
    REQUIRE(fs::exists(rig.event_folder / "templates" / "a.svg"));
}

TEST_CASE("a certificate goes to the data folder", "[box][requests]")
{
    RequestsRig rig;
    const auto source = rig.dir.path() / "stick" / "ca.pem";
    writeText(source, "x");
    auto answer = rig.spawn(rig.requests.importFile(source, ImportPlace::Certificates));
    rig.settings.runReady();
    REQUIRE(answer->value.has_value());
    REQUIRE(*answer->value == fs::path{"certificates/ca.pem"});
    REQUIRE(fs::exists(rig.data_folder / "certificates" / "ca.pem"));
}

TEST_CASE("a refused font leaves no file behind", "[box][requests]")
{
    RequestsRig rig;
    const auto source = rig.dir.path() / "stick" / "broken.ttf";
    writeText(source, "x");
    auto answer = rig.spawn(rig.requests.importFile(source, ImportPlace::Fonts));
    rig.settings.runReady();
    REQUIRE(answer->value.has_value());
    REQUIRE_FALSE(answer->value->has_value());
    REQUIRE(answer->value->error() == "this is no font");
    REQUIRE_FALSE(fs::exists(rig.event_folder / "fonts" / "broken.ttf"));
}
