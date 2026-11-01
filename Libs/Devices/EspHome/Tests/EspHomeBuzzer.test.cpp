// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <atomic>
#include <chrono>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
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
                  // Ten pings fit in, so a busy test machine never looks like a dead stream.
                  .stall_timeout = 1000ms,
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
        shutdown();
    }

    /// Shuts the buzzer down once, so a test may do it early.
    void shutdown()
    {
        if (not std::exchange(shut_down, true))
        {
            stdexec::sync_wait(buzzer.shutdown());
        }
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
    bool shut_down{false};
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

TEST_CASE("a button from before ESPHome 2026.1.3 presses too", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.pushLegacyButton(false);
    device.pushLegacyButton(true);
    device.pushLegacyButton(false);
    REQUIRE(within(1s, [&] { return rig.presses == 1; }));
}

TEST_CASE("a chunked stream with a burst of states is read whole", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    device.useChunks();
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    // Far more than one read holds, like the states a device with many entities sends on connecting.
    std::string burst;
    for (int sensor = 0; sensor < 100; ++sensor)
    {
        burst += std::format("event: state\ndata: {{\"id\":\"sensor/Temperature {}\",\"value\":21.5}}\n\n", sensor);
    }
    burst += "event: state\ndata: {not json}\n\n";
    device.push(burst);
    device.pushButton(false);
    device.pushButton(true);
    device.pushButton(false);
    REQUIRE(within(2s, [&] { return rig.presses == 1; }));
    // A broken event is skipped, and the stream stays open.
    REQUIRE(device.streamsOpened() == 1);
}

TEST_CASE("a press may ask for a new light right away", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    // The box answers a press with a new light, so the observer calls back into the buzzer.
    rig.buzzer.setPressObserver([&rig] {
        rig.buzzer.show(BuzzerLight::Countdown);
        ++rig.presses;
    });
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.pushButton(false);
    device.pushButton(true);
    device.pushButton(false);
    REQUIRE(within(1s, [&] { return rig.presses == 1; }));
    REQUIRE(within(2s, [&] { return not device.posts().empty(); }));
    REQUIRE(device.posts().back() == "/light/StatusLight/turn_on?effect=CountdownMode");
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
        // The stream may open before the rig listens, so the first health heard is Connecting or Ok.
        const std::scoped_lock lock{rig.mutex};
        REQUIRE(rig.healths.front() != DeviceHealth::Error);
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
    REQUIRE(within(3s, [&] { return device.streamsOpened() >= 2; }));
}

TEST_CASE("effects are posted, newest first", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    // The first answer takes long enough that both later effects are asked for while it runs.
    device.slowAnswers(500ms);
    rig.buzzer.show(BuzzerLight::Countdown);
    REQUIRE(within(1s, [&] { return device.posts().size() == 1; }));
    rig.buzzer.show(BuzzerLight::Idle);
    rig.buzzer.show(BuzzerLight::PrintWindow);
    REQUIRE(within(3s, [&] { return device.posts().size() == 2; }));
    std::this_thread::sleep_for(600ms);
    REQUIRE(device.posts() == std::vector<std::string>{"/light/StatusLight/turn_on?effect=CountdownMode",
                                                       "/light/StatusLight/turn_on?effect=PrintWindow"});
}

// A show() that comes while the stream opens would otherwise reach the device twice, once on its own and once
// as the wanted effect after the connect.
TEST_CASE("an effect the device already shows is not sent again", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    rig.buzzer.show(BuzzerLight::Idle);
    REQUIRE(within(1s, [&] { return device.posts().size() == 1; }));
    rig.buzzer.show(BuzzerLight::Idle);
    std::this_thread::sleep_for(300ms);
    REQUIRE(device.posts().size() == 1);
    rig.buzzer.show(BuzzerLight::Countdown);
    REQUIRE(within(1s, [&] { return device.posts().size() == 2; }));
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
    // An effect asked for before the stream opens is only sent on connecting, so the test waits for the stream.
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    rig.buzzer.show(BuzzerLight::Off);
    REQUIRE(within(2s, [&] { return device.posts().size() == 1; }));
    REQUIRE(device.posts().front() == "/light/StatusLight/turn_off");
}

TEST_CASE("shutdown completes with a stream open", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    const auto started = std::chrono::steady_clock::now();
    rig.shutdown();
    REQUIRE(std::chrono::steady_clock::now() - started < 1s);
}

TEST_CASE("shutdown completes while a command hangs", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    BuzzerRig rig{device.url()};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    device.slowAnswers(5s);
    rig.buzzer.show(BuzzerLight::Idle);
    REQUIRE(within(1s, [&] { return device.posts().size() == 1; }));
    const auto started = std::chrono::steady_clock::now();
    rig.shutdown();
    // Well below the rig's request timeout, so only cancelling the command can pass.
    REQUIRE(std::chrono::steady_clock::now() - started < 300ms);
}

TEST_CASE("a device named by its host name is followed and shut down", "[esphome][buzzer]")
{
    Pbox::Testing::FakeEspHome device;
    // The name goes through a real lookup, as photobox-trigger-1.local does at an event.
    auto url = device.url();
    url.replace(url.find("127.0.0.1"), std::string_view{"127.0.0.1"}.size(), "localhost");
    BuzzerRig rig{url};
    REQUIRE(within(2s, [&] { return device.streamsOpened() == 1; }));
    rig.buzzer.show(BuzzerLight::Idle);
    REQUIRE(within(2s, [&] { return device.posts().size() == 1; }));
    const auto started = std::chrono::steady_clock::now();
    rig.shutdown();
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
    rig.shutdown();
    REQUIRE(std::chrono::steady_clock::now() - shutdown_started < 1s);
}
