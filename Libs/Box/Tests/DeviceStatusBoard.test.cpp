// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <Pbox/Box/DeviceStatusBoard.hpp>
#include <Pbox/Box/Devices.hpp>
#include <Pbox/Testing/TestBuzzer.hpp>
#include <Pbox/Testing/TestPrinter.hpp>
#include <Pbox/Testing/TestShare.hpp>
#include <Pbox/Testing/TestStorage.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
using Pbox::DeviceHealth;
using Pbox::DeviceKind;
using Pbox::Testing::TestPrinter;

// Safe across threads where the plain test storage is not, and it says what waits for one target.
class CountingStorage final : public Pbox::PhotoStorage
{
  public:
    Pbox::KeepSender keep(Pbox::EncodedImage image, std::optional<Pbox::RawPhoto> raw, Pbox::PhotoName name) override
    {
        return inner_.keep(std::move(image), std::move(raw), std::move(name));
    }

    void resend(std::string /*target_id*/) override
    {
        ++resent;
    }

    Pbox::ShutdownSender shutdown() override
    {
        return inner_.shutdown();
    }

    std::map<std::string, std::size_t> backlog() const override
    {
        return {{"nas", 2}};
    }

    bool savesFailing() const override
    {
        return false;
    }

    std::optional<std::uint64_t> freeBytes() const override
    {
        return free_bytes;
    }

    std::atomic_int resent{0};
    /// Set before the board reads it.
    std::optional<std::uint64_t> free_bytes;

  private:
    Pbox::Testing::TestStorage inner_;
};

Pbox::BuiltDevices withPrinter()
{
    Pbox::BuiltDevices devices;
    devices.printer = std::make_unique<TestPrinter>();
    return devices;
}

TestPrinter *printerOf(const Pbox::BuiltDevices &devices)
{
    return static_cast<TestPrinter *>(devices.printer.get());
}

Pbox::BuiltDevices withStorage()
{
    Pbox::BuiltDevices devices;
    devices.storage = std::make_unique<CountingStorage>();
    return devices;
}

CountingStorage &storageOf(const Pbox::BuiltDevices &devices)
{
    return *static_cast<CountingStorage *>(devices.storage.get());
}
} // namespace

TEST_CASE("the camera row is there from the start", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    const auto rows = board.rows();
    REQUIRE(rows.size() == 1);
    REQUIRE(rows.front().kind == DeviceKind::Camera);
    REQUIRE(rows.front().health == DeviceHealth::Connecting);
}

TEST_CASE("follow lists the devices in a fixed order", "[box][status]")
{
    Pbox::BoxSettings box;
    box.storage.push_back({.id = "nas"});
    box.phone_download = Pbox::PhoneDownloadSettings{.address = "http://192.168.4.1:8080"};
    auto devices = withPrinter();
    devices.share = std::make_unique<Pbox::Testing::TestShare>();
    devices.buzzers.emplace_back("button-1", std::make_unique<Pbox::Testing::TestBuzzer>());
    devices.camera_light = std::make_unique<Pbox::Testing::TestCameraLight>();
    devices.camera_light_id = "ring";
    devices.left_out = {{.name = "gone", .kind = DeviceKind::Buzzer, .health = DeviceHealth::Error}};

    Pbox::DeviceStatusBoard board;
    board.follow(devices, box);

    std::vector<std::string> names;
    for (const auto &row : board.rows())
    {
        names.push_back(row.name);
    }
    REQUIRE(names ==
            std::vector<std::string>{"camera", "printer", "nas", "phone_download", "button-1", "ring", "gone"});
}

TEST_CASE("waiting photos show on their target's row", "[box][status]")
{
    Pbox::BoxSettings box;
    box.storage.push_back({.id = "nas"});
    auto devices = withStorage();
    Pbox::DeviceStatusBoard board;
    board.follow(devices, box);
    const auto rows = board.rows();
    REQUIRE(rows.at(1).detail == "2 Fotos warten");
    REQUIRE(rows.at(1).waiting == 2);
}

TEST_CASE("a report from an old set of devices is dropped", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    const Pbox::BoxSettings box;
    auto first = withPrinter();
    auto *old_printer = printerOf(first);
    board.follow(first, box);
    auto second = withPrinter();
    board.follow(second, box);
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    old_printer->setHealth(DeviceHealth::Error);
    REQUIRE(changes == 0);
    REQUIRE(board.rows().at(1).health == DeviceHealth::Ok);
}

TEST_CASE("a report after forget is dropped and only the camera row stays", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    const Pbox::BoxSettings box;
    auto devices = withPrinter();
    auto *printer = printerOf(devices);
    board.follow(devices, box);
    board.forget();
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    printer->setHealth(DeviceHealth::Error);
    REQUIRE(changes == 0);
    REQUIRE(board.rows().size() == 1);
}

TEST_CASE("resend reaches the storage only while it is followed", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    const Pbox::BoxSettings box;
    auto devices = withStorage();
    auto &storage = storageOf(devices);
    board.follow(devices, box);
    board.resend("nas");
    REQUIRE(storage.resent == 1);
    board.forget();
    board.resend("nas");
    REQUIRE(storage.resent == 1);
}

TEST_CASE("the camera row stays through a rebuild", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    const Pbox::BoxSettings box;
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    board.setCameraHealth(DeviceHealth::Error);
    board.setCameraHealth(DeviceHealth::Error);
    REQUIRE(changes == 1);
    auto devices = withPrinter();
    board.follow(devices, box);
    REQUIRE(board.rows().front().health == DeviceHealth::Error);
    board.forget();
    REQUIRE(board.rows().front().health == DeviceHealth::Error);
}

TEST_CASE("a camera in error says how to bring it back", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    REQUIRE(board.rows().front().detail.empty());
    board.setCameraHealth(DeviceHealth::Error);
    REQUIRE(board.rows().front().detail == "Kamera aus- und wieder einschalten. Die Box findet sie danach von selbst.");
    board.setCameraHealth(DeviceHealth::Ok);
    REQUIRE(board.rows().front().detail.empty());
}

// With the rows' lock held around the observer, this test would hang.
TEST_CASE("the observer may read the rows", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    const Pbox::BoxSettings box;
    auto devices = withPrinter();
    auto *printer = printerOf(devices);
    board.follow(devices, box);
    std::vector<Pbox::DeviceStatus> seen;
    board.setObserver([&] { seen = board.rows(); });
    printer->setHealth(DeviceHealth::Error);
    REQUIRE(seen.at(1).health == DeviceHealth::Error);
}

TEST_CASE("a cleared observer hears nothing", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    int changes{0};
    board.setObserver([&changes] { ++changes; });
    board.setObserver({});
    board.setCameraHealth(DeviceHealth::Error);
    REQUIRE(changes == 0);
}

// The sanitizers do most of the checking here, because the rows' lock also guards the storage's lifetime.
TEST_CASE("the rows can be read while the devices change", "[box][status]")
{
    Pbox::DeviceStatusBoard board;
    Pbox::BoxSettings box;
    box.storage.push_back({.id = "nas"});
    std::atomic_bool done{false};
    std::atomic_int reads{0};
    std::jthread reader{[&] {
        while (not done)
        {
            const auto rows = board.rows();
            board.resend("nas");
            ++reads;
        }
    }};
    // The reader may start late on a busy machine, so the devices keep changing until it has read at least once.
    for (int round = 0; round < 200 or reads == 0; ++round)
    {
        auto devices = withStorage();
        board.follow(devices, box);
        board.forget();
    }
    done = true;
    reader.join();
    REQUIRE(reads > 0);
}

TEST_CASE("low space shows in the event folder row", "[box][status]")
{
    auto devices = withStorage();
    Pbox::DeviceStatusBoard board;
    board.follow(devices, {});
    // Rounded down, so the box never claims more space than it has.
    storageOf(devices).free_bytes = 1'480'000'000;
    const auto rows = board.rows();
    const auto folder =
        std::ranges::find_if(rows, [](const Pbox::DeviceStatus &row) { return row.name == "Event-Ordner"; });
    REQUIRE(folder != rows.end());
    REQUIRE(folder->kind == DeviceKind::LocalFolder);
    REQUIRE(folder->health == DeviceHealth::Error);
    REQUIRE(folder->detail == "Speicher fast voll: noch 1,4 GB frei");
}

TEST_CASE("enough space or an unknown one adds no row", "[box][status]")
{
    auto devices = withStorage();
    Pbox::DeviceStatusBoard board;
    board.follow(devices, {});
    const auto has_folder_row = [&board] {
        return std::ranges::any_of(board.rows(),
                                   [](const Pbox::DeviceStatus &row) { return row.name == "Event-Ordner"; });
    };
    REQUIRE_FALSE(has_folder_row());
    storageOf(devices).free_bytes = 2'000'000'000;
    REQUIRE_FALSE(has_folder_row());
    storageOf(devices).free_bytes = 1'999'999'999;
    REQUIRE(has_folder_row());
}
