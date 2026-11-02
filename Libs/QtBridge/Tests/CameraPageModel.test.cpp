// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QSignalSpy>
#include <QVariantMap>
#include <utility>
#include <vector>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <Pbox/Ui/CameraPageModel.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"

using Pbox::Testing::AdminRig;

namespace
{
using Applied = std::vector<std::pair<std::string, std::string>>;

void giveCameraSettings(AdminRig &f)
{
    f.rig.camera_settings.settings = {
        {.id = "iso", .label = "ISO", .value = "100", .choices = {"100", "200", "400"}},
        {.id = "autofocus", .label = "Autofokus", .kind = Pbox::SettingKind::Toggle, .value = "0"},
    };
}

QVariantMap rowOf(const Pbox::Ui::CameraPageModel &camera, int row)
{
    return camera.settings().at(row).toMap();
}
} // namespace

TEST_CASE("the page lists what the camera reports", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    REQUIRE(camera.settings().isEmpty());
    camera.refresh();
    f.settle();
    REQUIRE(camera.connected());
    REQUIRE(camera.problem().isEmpty());
    REQUIRE(camera.settings().size() == 2);
    const auto iso = rowOf(camera, 0);
    REQUIRE(iso.value(QStringLiteral("id")).toString() == QStringLiteral("iso"));
    REQUIRE(iso.value(QStringLiteral("label")).toString() == QStringLiteral("ISO"));
    REQUIRE(iso.value(QStringLiteral("kind")).toInt() == 0);
    REQUIRE(iso.value(QStringLiteral("value")).toString() == QStringLiteral("100"));
    REQUIRE(iso.value(QStringLiteral("choices")).toStringList().size() == 3);
    REQUIRE_FALSE(iso.value(QStringLiteral("readOnly")).toBool());
}

TEST_CASE("autofocus is something to do, whatever the camera calls it", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    REQUIRE(rowOf(camera, 1).value(QStringLiteral("kind")).toInt() == 4);
    camera.focusNow();
    f.settle();
    REQUIRE(f.rig.camera_settings.focuses == 1);
}

TEST_CASE("a changed value reaches the camera and the event", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    f.settle();
    REQUIRE(f.rig.camera_settings.applied == Applied{{"iso", "400"}});
    // The page shows what the camera has now.
    REQUIRE(rowOf(camera, 0).value(QStringLiteral("value")).toString() == QStringLiteral("400"));
    // Nothing is saved until the admin applies.
    REQUIRE(f.rig.controller.snapshot().event.camera.empty());
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.camera.at("iso") == "400");
}

TEST_CASE("discard puts the camera back", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();

    SECTION("to what it had when the event saves nothing")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.settle();
        f.admin.discard();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
        REQUIRE(f.rig.camera_settings.desired.empty());
        REQUIRE(rowOf(camera, 0).value(QStringLiteral("value")).toString() == QStringLiteral("100"));
        // The draft goes too, so the next apply saves nothing.
        f.admin.apply();
        f.settle();
        REQUIRE(f.rig.controller.snapshot().event.camera.empty());
    }

    SECTION("to the saved value when there is one")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("200"));
        f.settle();
        f.admin.apply();
        f.settle();
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.settle();
        f.admin.discard();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "200"});
        REQUIRE(f.rig.camera_settings.desired.at("iso") == "200");
    }

    SECTION("and leaves it alone when nothing was changed")
    {
        f.admin.discard();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.empty());
    }
}

TEST_CASE("a value the camera refuses joins nothing and says so", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    camera.apply(QStringLiteral("iso"), QStringLiteral("999"));
    f.settle();
    REQUIRE_FALSE(camera.problem().isEmpty());
    // The answer to the question that follows must not hide it.
    REQUIRE(camera.connected());
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.camera.empty());
    camera.apply(QStringLiteral("iso"), QStringLiteral("200"));
    f.settle();
    REQUIRE(camera.problem().isEmpty());
}

// A switch or slider moved on its own, and the same list would leave it where the admin put it.
TEST_CASE("a refused value builds the rows anew, so every control goes back", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    const QSignalSpy changed{&camera, &Pbox::Ui::CameraPageModel::settingsChanged};
    camera.apply(QStringLiteral("iso"), QStringLiteral("999"));
    f.settle();
    REQUIRE(changed.count() == 1);
    REQUIRE(rowOf(camera, 0).value(QStringLiteral("value")).toString() == QStringLiteral("100"));
    // Only that one answer.
    camera.refresh();
    f.settle();
    REQUIRE(changed.count() == 1);
}

TEST_CASE("a camera that fails to answer gives an empty page and a problem", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    REQUIRE(camera.settings().size() == 2);
    f.rig.camera_settings.fail_reads = true;
    camera.refresh();
    f.settle();
    REQUIRE(camera.settings().isEmpty());
    REQUIRE_FALSE(camera.connected());
    REQUIRE_FALSE(camera.problem().isEmpty());
    // Once it answers again, the page comes back.
    f.rig.camera_settings.fail_reads = false;
    camera.refresh();
    f.settle();
    REQUIRE(camera.settings().size() == 2);
    REQUIRE(camera.problem().isEmpty());
}

TEST_CASE("without camera settings the page says so", "[admin][camera]")
{
    AdminRig f{{}, std::chrono::minutes{5}, false};
    auto &camera = *f.admin.camera();
    REQUIRE_FALSE(camera.problem().isEmpty());
    REQUIRE_FALSE(camera.connected());
    // None of these has anything to reach.
    camera.refresh();
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    camera.focusNow();
    f.admin.discard();
    f.settle();
    REQUIRE(camera.settings().isEmpty());
}

TEST_CASE("a locked menu changes nothing on the camera", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    f.admin.lock();
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    camera.focusNow();
    f.settle();
    REQUIRE(f.rig.camera_settings.applied.empty());
    REQUIRE(f.rig.camera_settings.focuses == 0);
    f.admin.unlock(QString{});
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    f.settle();
    REQUIRE(f.rig.camera_settings.applied == Applied{{"iso", "400"}});
}

TEST_CASE("an answer that changes nothing leaves the rows alone", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    const QSignalSpy changed{&camera, &Pbox::Ui::CameraPageModel::settingsChanged};
    camera.refresh();
    f.settle();
    REQUIRE(changed.isEmpty());
}
