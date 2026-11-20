// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "CameraRig.hpp"

using namespace std::chrono_literals;
using Pbox::CameraSetting;
using Pbox::DeviceHealth;
using Pbox::SettingKind;
using Pbox::GPhoto2::Widget;
using Pbox::Testing::broken;
using Pbox::Testing::drive;
using Pbox::Testing::Next;
using Pbox::Testing::Rig;

namespace
{
using Write = std::pair<std::string, std::string>;

// A camera with Canon naming for ISO and autofocus and Nikon naming for the aperture.
void addWidgets(Pbox::Testing::FakeCameraScript &script)
{
    script.widgets["iso"] = Widget{.name = "iso",
                                   .label = "ISO Speed",
                                   .kind = SettingKind::Choice,
                                   .value = "Auto",
                                   .choices = {"Auto", "100", "200", "400", "800"},
                                   .read_only = false};
    script.widgets["f-number"] = Widget{.name = "f-number",
                                        .label = "F-Number",
                                        .kind = SettingKind::Choice,
                                        .value = "f/5.6",
                                        .choices = {"f/4", "f/5.6", "f/8"},
                                        .read_only = false};
    script.widgets["autofocusdrive"] = Widget{.name = "autofocusdrive",
                                              .label = "Drive Canon DSLR Autofocus",
                                              .kind = SettingKind::Toggle,
                                              .value = "0",
                                              .choices = {},
                                              .read_only = false};
}

struct SettingsRig : Rig
{
    explicit SettingsRig(std::deque<Next> plan = {})
        : Rig{std::move(plan)}
    {
        addWidgets(*script);
    }

    std::vector<CameraSetting> read()
    {
        std::vector<CameraSetting> settings;
        drive(manual.executor, camera.readSettings() | stdexec::then([&](std::vector<CameraSetting> result) {
                                   settings = std::move(result);
                               }));
        return settings;
    }

    void apply(std::string id, std::string value)
    {
        drive(manual.executor, camera.applySetting(std::move(id), std::move(value)));
    }

    std::vector<Write> writes()
    {
        const std::scoped_lock lock{script->mutex};
        return script->writes;
    }
};

const CameraSetting *find(const std::vector<CameraSetting> &settings, std::string_view id)
{
    const auto it = std::ranges::find(settings, id, &CameraSetting::id);
    return it == settings.end() ? nullptr : &*it;
}
} // namespace

TEST_CASE("settings use the first name the camera knows", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    const auto settings = rig.read();
    const auto *aperture = find(settings, "aperture");
    REQUIRE(aperture != nullptr);
    REQUIRE(aperture->label == "F-Number");
    REQUIRE(aperture->value == "f/5.6");
    REQUIRE(aperture->choices == std::vector<std::string>{"f/4", "f/5.6", "f/8"});
    REQUIRE(find(settings, "iso") != nullptr);
    REQUIRE(find(settings, "autofocus")->kind == SettingKind::Toggle);
}

TEST_CASE("settings the camera lacks are left out", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    const auto settings = rig.read();
    REQUIRE(find(settings, "focusmode") == nullptr);
    REQUIRE(find(settings, "shutterspeed") == nullptr);
    REQUIRE(find(settings, "exposurecompensation") == nullptr);
    // The order follows kCuratedSettings.
    std::vector<std::string> ids;
    std::ranges::transform(settings, std::back_inserter(ids), &CameraSetting::id);
    REQUIRE(ids == std::vector<std::string>{"iso", "aperture", "autofocus"});
}

TEST_CASE("reading settings while disconnected fails", "[gphoto2camera]")
{
    SettingsRig rig{{Next::NoCamera}};
    rig.manual.executor.runReady();
    REQUIRE_THROWS_AS(rig.read(), Pbox::GPhoto2::Error);
}

TEST_CASE("applying a setting writes the resolved name", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    rig.apply("aperture", "f/8");
    REQUIRE(rig.writes() == std::vector<Write>{{"f-number", "f/8"}});
    REQUIRE(find(rig.read(), "aperture")->value == "f/8");
}

TEST_CASE("applying while disconnected fails", "[gphoto2camera]")
{
    SettingsRig rig{{Next::NoCamera}};
    rig.manual.executor.runReady();
    REQUIRE_THROWS_AS(rig.apply("iso", "400"), Pbox::GPhoto2::Error);
    REQUIRE(rig.writes().empty());
}

TEST_CASE("applying an unknown id fails", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    REQUIRE_THROWS_AS(rig.apply("whitebalance", "Daylight"), std::invalid_argument);
}

TEST_CASE("applying a setting the camera lacks fails", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    REQUIRE_THROWS_AS(rig.apply("shutterspeed", "1/125"), std::invalid_argument);
}

TEST_CASE("applying a read-only setting fails", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.script->widgets["iso"].read_only = true;
    rig.manual.executor.runReady();
    REQUIRE_THROWS_AS(rig.apply("iso", "400"), std::invalid_argument);
    REQUIRE(rig.writes().empty());
}

TEST_CASE("focus now drives autofocus", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    drive(rig.manual.executor, rig.camera.focusNow());
    REQUIRE(rig.writes() == std::vector<Write>{{"autofocusdrive", "1"}});
}

TEST_CASE("focus now fails on a camera without autofocus", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.script->widgets.erase("autofocusdrive");
    rig.manual.executor.runReady();
    REQUIRE_THROWS_AS(drive(rig.manual.executor, rig.camera.focusNow()), std::invalid_argument);
}

TEST_CASE("desired settings are applied after every reconnect", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.camera.setDesiredSettings({{"iso", "400"}});
    rig.manual.executor.runReady();
    REQUIRE(std::ranges::count(rig.writes(), Write{"iso", "400"}) == 1);

    // A failed photo drops the device, and the next connect applies the settings again.
    rig.script->captures.emplace_back(broken());
    rig.capture();
    rig.manual.executor.advanceBy(1100ms);
    REQUIRE(rig.script->connects == 2);
    REQUIRE(std::ranges::count(rig.writes(), Write{"iso", "400"}) == 2);
}

TEST_CASE("desired settings reach a camera that is already connected", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    rig.camera.setDesiredSettings({{"aperture", "f/4"}});
    rig.manual.executor.runReady();
    REQUIRE(rig.writes() == std::vector<Write>{{"f-number", "f/4"}});
}

TEST_CASE("a failing desired setting does not block the connect", "[gphoto2camera]")
{
    SettingsRig rig;
    // The map applies aperture first, so the valid ISO comes after the failure.
    rig.camera.setDesiredSettings({{"aperture", "f/1.2"}, {"focusmode", "One Shot"}, {"iso", "400"}});
    rig.manual.executor.advanceBy(1100ms);
    REQUIRE(rig.health_log.back() == DeviceHealth::Ok);
    REQUIRE(rig.writes() == std::vector<Write>{{"iso", "400"}});
}

TEST_CASE("settings work that has not run when shutdown begins completes stopped", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.manual.executor.runReady();
    bool was_stopped{false};
    rig.scope.spawn(rig.camera.readSettings() | stdexec::then([](std::vector<CameraSetting>) {}) |
                    stdexec::upon_error([](std::exception_ptr) noexcept {}) |
                    stdexec::upon_stopped([&]() noexcept { was_stopped = true; }));
    rig.shutdown();
    REQUIRE(was_stopped);
}

TEST_CASE("desired settings follow the curated order and never drive autofocus", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.camera.setDesiredSettings({{"aperture", "f/4"}, {"autofocus", "1"}, {"iso", "400"}});
    rig.manual.executor.runReady();
    REQUIRE(rig.writes() == std::vector<Write>{{"iso", "400"}, {"f-number", "f/4"}});
}

namespace
{
void addCaptureTarget(Pbox::Testing::FakeCameraScript &script, std::vector<std::string> choices)
{
    script.widgets["capturetarget"] = Widget{.name = "capturetarget",
                                             .label = "Capture Target",
                                             .kind = SettingKind::Choice,
                                             .value = choices.front(),
                                             .choices = std::move(choices),
                                             .read_only = false};
}

bool keeping(SettingsRig &rig)
{
    const std::scoped_lock lock{rig.script->mutex};
    return rig.script->keeping;
}
} // namespace

TEST_CASE("keeping photos switches the camera to its card on connect", "[gphoto2camera]")
{
    SettingsRig rig;
    addCaptureTarget(*rig.script, {"Internal RAM", "Memory card"});
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    REQUIRE(std::ranges::count(rig.writes(), Write{"capturetarget", "Memory card"}) == 1);
    REQUIRE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::OnCard);
}

TEST_CASE("keeping photos turned on while connected applies at once", "[gphoto2camera]")
{
    SettingsRig rig;
    addCaptureTarget(*rig.script, {"Internal RAM", "Memory card"});
    rig.manual.executor.runReady();
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::Off);
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    REQUIRE(std::ranges::count(rig.writes(), Write{"capturetarget", "Memory card"}) == 1);
    REQUIRE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::OnCard);
}

TEST_CASE("a camera without a card target deletes its photos", "[gphoto2camera]")
{
    SettingsRig rig;
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    REQUIRE_FALSE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::NotPossible);
}

TEST_CASE("a camera without a card choice deletes its photos", "[gphoto2camera]")
{
    SettingsRig rig;
    addCaptureTarget(*rig.script, {"Internal RAM"});
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    REQUIRE_FALSE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::NotPossible);
}

TEST_CASE("turning keeping off leaves the capture target alone", "[gphoto2camera]")
{
    SettingsRig rig;
    addCaptureTarget(*rig.script, {"Internal RAM", "Memory card"});
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    const auto before = std::ranges::count_if(rig.writes(), [](const Write &w) { return w.first == "capturetarget"; });
    REQUIRE(before == 1);
    rig.camera.setKeepPhotosOnCamera(false);
    rig.manual.executor.runReady();
    REQUIRE_FALSE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::Off);
    REQUIRE(std::ranges::count_if(rig.writes(), [](const Write &w) { return w.first == "capturetarget"; }) == before);
}

TEST_CASE("a failed card write deletes the photos", "[gphoto2camera]")
{
    SettingsRig rig;
    addCaptureTarget(*rig.script, {"Internal RAM", "Memory card"});
    rig.script->failing_writes.insert("capturetarget");
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    REQUIRE_FALSE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::NotPossible);
}

TEST_CASE("a read-only card target deletes the photos", "[gphoto2camera]")
{
    SettingsRig rig;
    addCaptureTarget(*rig.script, {"Internal RAM", "Memory card"});
    rig.script->widgets["capturetarget"].read_only = true;
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    REQUIRE_FALSE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::NotPossible);
    REQUIRE(std::ranges::none_of(rig.writes(), [](const Write &w) { return w.first == "capturetarget"; }));
}

TEST_CASE("a reconnected camera keeps its photos again", "[gphoto2camera]")
{
    SettingsRig rig;
    addCaptureTarget(*rig.script, {"Internal RAM", "Memory card"});
    rig.camera.setKeepPhotosOnCamera(true);
    rig.manual.executor.runReady();
    REQUIRE(keeping(rig));

    // A failed photo drops the device, and the fresh one has to be told again.
    {
        const std::scoped_lock lock{rig.script->mutex};
        rig.script->keeping = false;
    }
    rig.script->captures.emplace_back(broken());
    rig.capture();
    rig.manual.executor.advanceBy(1100ms);
    REQUIRE(rig.script->connects == 2);
    REQUIRE(keeping(rig));
    REQUIRE(rig.camera.photoKeeping() == Pbox::PhotoKeeping::OnCard);
    REQUIRE(std::ranges::count(rig.writes(), Write{"capturetarget", "Memory card"}) == 2);
}
