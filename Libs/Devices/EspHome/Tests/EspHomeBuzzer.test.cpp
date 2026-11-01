// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <Pbox/Devices/EspHome/EspHomeBuzzer.hpp>
#include <catch2/catch_test_macros.hpp>
#include <stdexec/execution.hpp>
#include "FakeEspHome.hpp"
#include "Waiting.hpp"

using namespace std::chrono_literals;
using Pbox::BuzzerLight;
using Pbox::DeviceHealth;
using Pbox::Testing::within;

namespace
{
// A buzzer with short timeouts, always shut down so a failing check never ends in terminate.
struct BuzzerRig
{
    explicit BuzzerRig(std::string url)
        : buzzer{{.url = std::move(url),
                  .stall_timeout = 300ms,
                  .first_retry = 50ms,
                  .max_retry = 200ms,
                  .request_timeout = 1000ms}}
    {
        buzzer.setPressObserver([this] { ++presses; });
        buzzer.setHealthObserver([this](DeviceHealth health) {
            const std::scoped_lock lock{mutex};
            healths.push_back(health);
        });
    }
    BuzzerRig(const BuzzerRig &) = delete;
    BuzzerRig &operator=(const BuzzerRig &) = delete;
    BuzzerRig(BuzzerRig &&) = delete;
    BuzzerRig &operator=(BuzzerRig &&) = delete;
    ~BuzzerRig()
    {
        stdexec::sync_wait(buzzer.shutdown());
    }

    DeviceHealth health()
    {
        const std::scoped_lock lock{mutex};
        return healths.back();
    }

    Pbox::EspHomeBuzzer buzzer;
    std::atomic_int presses{0};
    std::mutex mutex;
    std::vector<DeviceHealth> healths;
};
} // namespace

TEST_CASE("a release is a press", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.pushButton(false);
    device.pushButton(true);
    device.pushButton(false);
    REQUIRE(within(1s, [&] { return rig.presses == 1; }));
    device.pushButton(false);
    std::this_thread::sleep_for(100ms);
    REQUIRE(rig.presses == 1);
}

TEST_CASE("the first state after connecting is no press", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.pushButton(false);
    std::this_thread::sleep_for(100ms);
    REQUIRE(rig.presses == 0);
}

TEST_CASE("a press held over a dropped connection does not count", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.pushButton(false);
    device.pushButton(true);
    std::this_thread::sleep_for(50ms);
    device.dropStreams();
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 2; }));
    device.pushButton(false);
    std::this_thread::sleep_for(100ms);
    REQUIRE(rig.presses == 0);
}

TEST_CASE("health follows the stream", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return rig.health() == DeviceHealth::Ok; }));
    {
        const std::scoped_lock lock{rig.mutex};
        REQUIRE(rig.healths.front() == DeviceHealth::Connecting);
    }
    device.stop();
    REQUIRE(within(2s, [&] { return rig.health() == DeviceHealth::Error; }));
    device.start();
    REQUIRE(within(2s, [&] { return rig.health() == DeviceHealth::Ok; }));
}

TEST_CASE("a silent stream is opened again", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.silence();
    REQUIRE(within(1s, [&] { return device.streamsOpened() >= 2; }));
}

TEST_CASE("effects are posted, newest first", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.slowAnswers(200ms);
    rig.buzzer.show(BuzzerLight::Countdown);
    REQUIRE(within(1s, [&] { return device.posts().size() == 1; }));
    rig.buzzer.show(BuzzerLight::Idle);
    rig.buzzer.show(BuzzerLight::PrintWindow);
    REQUIRE(within(2s, [&] { return device.posts().size() == 2; }));
    std::this_thread::sleep_for(300ms);
    REQUIRE(device.posts() == std::vector<std::string>{"/light/StatusLight/turn_on?effect=CountdownMode",
                                                       "/light/StatusLight/turn_on?effect=PrintWindow"});
}

TEST_CASE("the wanted effect is sent again after a reconnect", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    rig.buzzer.show(BuzzerLight::Idle);
    REQUIRE(within(1s, [&] { return device.posts().size() == 1; }));
    device.dropStreams();
    REQUIRE(within(2s, [&] { return device.posts().size() == 2; }));
    REQUIRE(device.posts().back() == "/light/StatusLight/turn_on?effect=IdleMode");
}

TEST_CASE("Off turns the light off", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    // Once the stream is open, an effect is sent once. Before, it is also sent again on connecting.
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    rig.buzzer.show(BuzzerLight::Off);
    REQUIRE(within(2s, [&] { return device.posts().size() == 1; }));
    REQUIRE(device.posts().front() == "/light/StatusLight/turn_off");
}

TEST_CASE("shutdown completes with a stream open", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    Pbox::EspHomeBuzzer buzzer{{.url = device.url()}};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    const auto started = std::chrono::steady_clock::now();
    stdexec::sync_wait(buzzer.shutdown());
    REQUIRE(std::chrono::steady_clock::now() - started < 1s);
}

TEST_CASE("an unreachable device never blocks", "[esphome][buzzer]")
{
    std::optional<Pbox::Testing::FakeEspHome> device{std::in_place};
    const auto url = device->url();
    device.reset();
    BuzzerRig rig{url};
    const auto started = std::chrono::steady_clock::now();
    rig.buzzer.show(BuzzerLight::Idle);
    REQUIRE(std::chrono::steady_clock::now() - started < 50ms);
    REQUIRE(within(2s, [&] { return rig.health() == DeviceHealth::Error; }));
    const auto shutdown_started = std::chrono::steady_clock::now();
    stdexec::sync_wait(rig.buzzer.shutdown());
    REQUIRE(std::chrono::steady_clock::now() - shutdown_started < 1s);
}
