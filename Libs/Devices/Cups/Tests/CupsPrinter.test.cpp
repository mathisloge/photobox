// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <Pbox/Core/AsioExecutor.hpp>
#include <Pbox/Core/WarningBoard.hpp>
#include <Pbox/Devices/Cups/CupsPrinter.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cups/cups.h>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>
#include "IppEvePrinter.hpp"

using namespace std::chrono_literals;
using Pbox::DeviceHealth;

namespace
{
// A real printer thread, because CUPS blocks.
struct PrinterRig
{
    explicit PrinterRig(Pbox::CupsPrinterOptions options)
        : printer{Pbox::ExecutorScheduler{thread}, std::move(options)}
    {}
    PrinterRig(const PrinterRig &) = delete;
    PrinterRig &operator=(const PrinterRig &) = delete;
    PrinterRig(PrinterRig &&) = delete;
    PrinterRig &operator=(PrinterRig &&) = delete;
    ~PrinterRig()
    {
        stdexec::sync_wait(printer.shutdown());
        thread.stop();
    }

    Pbox::AsioExecutor thread{"printer"};
    Pbox::CupsPrinter printer;
};

std::vector<std::byte> photo()
{
    // Only ippeveprinter sees it, and it keeps the bytes as they are.
    std::vector<std::byte> bytes(200'000);
    for (std::size_t i = 0; i < bytes.size(); ++i)
    {
        bytes[i] = static_cast<std::byte>(i * 7);
    }
    bytes[0] = std::byte{0xFF};
    bytes[1] = std::byte{0xD8};
    return bytes;
}

std::vector<std::byte> contentOf(const std::filesystem::path &file)
{
    std::ifstream in{file, std::ios::binary};
    const std::vector<char> chars{std::istreambuf_iterator<char>{in}, {}};
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    return bytes;
}

template <class Condition>
bool within(std::chrono::milliseconds limit, Condition condition)
{
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (not condition())
    {
        if (std::chrono::steady_clock::now() > deadline)
        {
            return false;
        }
        std::this_thread::sleep_for(10ms);
    }
    return true;
}

// What a test board heard. The printer delivers from its own thread.
struct Heard
{
    struct Delivered
    {
        std::uint64_t channel;
        std::optional<std::vector<Pbox::GuestWarning>> warnings;
    };

    std::vector<Delivered> all() const
    {
        const std::scoped_lock lock{mutex};
        return delivered;
    }

    // The ids of the newest set, or none once it was taken back.
    std::vector<std::string> lastIds() const
    {
        const std::scoped_lock lock{mutex};
        std::vector<std::string> ids;
        if (not delivered.empty() and delivered.back().warnings.has_value())
        {
            for (const auto &warning : *delivered.back().warnings)
            {
                ids.push_back(warning.id);
            }
        }
        return ids;
    }

    mutable std::mutex mutex;
    std::vector<Delivered> delivered;
    Pbox::WarningBoard board{[this](std::uint64_t channel, std::optional<std::vector<Pbox::GuestWarning>> warnings) {
        const std::scoped_lock lock{mutex};
        delivered.push_back({.channel = channel, .warnings = std::move(warnings)});
    }};
};
} // namespace

TEST_CASE("a job reaches the printer with its copies", "[cups][printer]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    PrinterRig rig{{.destination = ipp.uri()}};
    stdexec::sync_wait(rig.printer.print({.image = Pbox::EncodedImage{photo()}, .copies = 2}));
    REQUIRE(within(2s, [&] { return ipp.documents().size() == 1; }));
    REQUIRE(within(2s, [&] { return contentOf(ipp.documents().front()) == photo(); }));
    REQUIRE(ipp.jobAttribute(1, "copies") == "2");
}

TEST_CASE("box options travel with the job", "[cups][printer]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    // ippeveprinter drops sizes it does not offer, and A4 is one it does.
    PrinterRig rig{{.destination = ipp.uri(), .options = {{"media", "iso_a4_210x297mm"}}}};
    stdexec::sync_wait(rig.printer.print({.image = Pbox::EncodedImage{photo()}, .copies = 1}));
    const auto media = ipp.jobAttribute(1, "media") + ipp.jobAttribute(1, "media-col");
    REQUIRE_THAT(media, Catch::Matchers::ContainsSubstring("iso_a4"));
}

TEST_CASE("an unreachable printer fails the job", "[cups][printer]")
{
    const auto destination = std::format("ipp://localhost:{}/ipp/print", Pbox::Testing::freePort());
    PrinterRig rig{{.destination = destination}};
    REQUIRE_THROWS_WITH(stdexec::sync_wait(rig.printer.print({.image = Pbox::EncodedImage{photo()}, .copies = 1})),
                        Catch::Matchers::ContainsSubstring(destination));
}

TEST_CASE("health follows the printer", "[cups][printer]")
{
    std::optional<Pbox::Testing::IppEvePrinter> ipp{std::in_place};
    PrinterRig rig{{.destination = ipp->uri(), .health_interval = 100ms}};
    std::atomic<DeviceHealth> health{DeviceHealth::Connecting};
    rig.printer.setHealthObserver([&](DeviceHealth now) { health = now; });
    REQUIRE(within(2s, [&] { return health == DeviceHealth::Ok; }));
    ipp.reset();
    REQUIRE(within(2s, [&] { return health == DeviceHealth::Error; }));
}

TEST_CASE("a printer that goes away warns guests", "[cups][printer][warnings]")
{
    std::optional<Pbox::Testing::IppEvePrinter> ipp{std::in_place};
    PrinterRig rig{{.destination = ipp->uri(), .health_interval = 100ms}};
    std::atomic<DeviceHealth> health{DeviceHealth::Connecting};
    rig.printer.setHealthObserver([&](DeviceHealth now) { health = now; });
    Heard heard;
    rig.printer.useWarningChannel(heard.board.open());
    REQUIRE(within(2s, [&] { return health == DeviceHealth::Ok; }));
    REQUIRE(heard.lastIds().empty());
    ipp.reset();
    REQUIRE(within(2s, [&] { return heard.lastIds() == std::vector<std::string>{"cups.problem"}; }));
}

TEST_CASE("a new warning channel hears the set at once", "[cups][printer][warnings]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    PrinterRig rig{{.destination = ipp.uri(), .health_interval = 100ms}};
    Heard first;
    rig.printer.useWarningChannel(first.board.open());
    // The first channel hears the set once two checks have run, so the printer is steady from here on.
    REQUIRE(within(2s, [&] { return not first.all().empty(); }));
    Heard heard;
    rig.printer.useWarningChannel(heard.board.open());
    const auto delivered = heard.all();
    REQUIRE(delivered.size() == 1);
    REQUIRE(delivered.front().warnings == std::vector<Pbox::GuestWarning>{});
}

TEST_CASE("a new printer leaves an inherited channel alone until it has checked twice", "[cups][printer][warnings]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    PrinterRig rig{{.destination = ipp.uri(), .health_interval = 300ms}};
    Heard heard;
    rig.printer.useWarningChannel(heard.board.open());
    // Only one check can have run, so the inherited warnings are not replaced by an empty set yet.
    std::this_thread::sleep_for(150ms);
    REQUIRE(heard.all().empty());
    REQUIRE(within(2s, [&] { return not heard.all().empty(); }));
    REQUIRE(heard.all().front().warnings == std::vector<Pbox::GuestWarning>{});
}

TEST_CASE("a closed channel hears nothing", "[cups][printer][warnings]")
{
    std::optional<Pbox::Testing::IppEvePrinter> ipp{std::in_place};
    PrinterRig rig{{.destination = ipp->uri(), .health_interval = 100ms}};
    std::atomic<DeviceHealth> health{DeviceHealth::Connecting};
    rig.printer.setHealthObserver([&](DeviceHealth now) { health = now; });
    Heard heard;
    rig.printer.useWarningChannel(heard.board.open());
    REQUIRE(within(2s, [&] { return health == DeviceHealth::Ok; }));
    // Taken back and dropped at once, so the printer holds a closed channel now.
    rig.printer.useWarningChannel({});
    const auto before = heard.all().size();
    ipp.reset();
    REQUIRE(within(2s, [&] { return health == DeviceHealth::Error; }));
    // A few more checks, more than the two a warning needs.
    std::this_thread::sleep_for(500ms);
    REQUIRE(heard.all().size() == before);
}

TEST_CASE("handing over a channel returns the old one", "[cups][printer][warnings]")
{
    std::optional<Pbox::Testing::IppEvePrinter> ipp{std::in_place};
    PrinterRig rig{{.destination = ipp->uri(), .health_interval = 100ms}};
    Heard heard;
    REQUIRE_FALSE(rig.printer.useWarningChannel(heard.board.open()).open());
    REQUIRE(within(2s, [&] { return not heard.all().empty(); }));
    const auto first = heard.all().front().channel;
    ipp.reset();
    REQUIRE(within(2s, [&] { return heard.lastIds() == std::vector<std::string>{"cups.problem"}; }));
    auto old = rig.printer.useWarningChannel(heard.board.open());
    REQUIRE(old.open());
    // The new channel heard the set at once.
    const auto handed = heard.all().back();
    REQUIRE(handed.channel != first);
    REQUIRE(handed.warnings.has_value());
    REQUIRE(handed.warnings->size() == 1);
    old = Pbox::WarningChannel{};
    REQUIRE(heard.all().back().channel == first);
    REQUIRE_FALSE(heard.all().back().warnings.has_value());
}

// A queue name goes through the CUPS scheduler, so without one the printer is not set up.
TEST_CASE("a queue CUPS does not know is reported", "[cups][printer]")
{
    // The environment, not cupsSetServer(), because the health check runs on the printer's own thread.
    const Pbox::Testing::CupsServerForTest server{std::format("127.0.0.1:{}", Pbox::Testing::freePort())};
    PrinterRig rig{{.destination = "nope", .health_interval = 100ms}};
    std::atomic<DeviceHealth> health{DeviceHealth::Connecting};
    rig.printer.setHealthObserver([&](DeviceHealth now) { health = now; });
    REQUIRE(within(3s, [&] { return health == DeviceHealth::Error; }));
}

TEST_CASE("shutdown completes during a health check", "[cups][printer]")
{
    const Pbox::Testing::IppEvePrinter ipp;
    const PrinterRig rig{{.destination = ipp.uri()}};
}

TEST_CASE("a stopped job completes at once while the printer thread is stuck", "[cups][printer]")
{
    // It takes the connection but never answers, like a printer that hangs. The
    // first health check then holds the printer thread while the job waits.
    const Pbox::Testing::LocalSocket silent{true};
    const auto started = std::chrono::steady_clock::now();
    {
        PrinterRig rig{{.destination = std::format("ipp://127.0.0.1:{}/ipp/print", silent.port()),
                        .health_interval = 1h,
                        .timeout = 500ms}};
        exec::async_scope scope;
        std::atomic_bool stopped{false};
        scope.spawn(rig.printer.print({.image = Pbox::EncodedImage{photo()}, .copies = 1}) |
                    stdexec::upon_error([](std::exception_ptr) noexcept {}) |
                    stdexec::upon_stopped([&]() noexcept { stopped = true; }));
        std::this_thread::sleep_for(100ms);
        const auto stop_requested = std::chrono::steady_clock::now();
        scope.request_stop();
        stdexec::sync_wait(scope.on_empty());
        REQUIRE(stopped);
        REQUIRE(std::chrono::steady_clock::now() - stop_requested < 100ms);
    }
    // The health check gave up after its timeout, so shutdown did not wait forever.
    REQUIRE(std::chrono::steady_clock::now() - started < 5s);
}

TEST_CASE("shutdown does not wait for a printer that stops answering", "[cups][printer]")
{
    const Pbox::Testing::LocalSocket silent{true};
    std::optional<PrinterRig> rig{
        std::in_place,
        Pbox::CupsPrinterOptions{.destination = std::format("ipp://127.0.0.1:{}/ipp/print", silent.port()),
                                 .health_interval = 1h,
                                 .timeout = 20s}};
    exec::async_scope scope;
    scope.spawn(rig->printer.print({.image = Pbox::EncodedImage{photo()}, .copies = 1}) |
                stdexec::upon_error([](std::exception_ptr) noexcept {}));
    // The health check is now waiting for an answer that never comes.
    std::this_thread::sleep_for(200ms);
    const auto started = std::chrono::steady_clock::now();
    scope.request_stop();
    stdexec::sync_wait(scope.on_empty());
    rig.reset();
    // Far below the 20 s timeout, so the wait was cut short and did not run out.
    REQUIRE(std::chrono::steady_clock::now() - started < 5s);
}
