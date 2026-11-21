// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QSignalSpy>
#include <QStringList>
#include <QVariantMap>
#include <chrono>
#include <memory>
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
        {.id = "autofocus", .label = "Autofokus", .kind = Pbox::SettingKind::Toggle, .value = "0", .choices = {}},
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
    // Nothing is saved until its page's section saves it.
    REQUIRE(f.rig.controller.snapshot().event.camera.empty());
    camera.section()->apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.camera.at("iso") == "400");
}

TEST_CASE("a camera value makes the Kamera section changed", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    auto &section = *camera.section();
    camera.refresh();
    f.settle();
    REQUIRE(section.label() == QStringLiteral("Kamera"));
    REQUIRE_FALSE(section.waitsForGuests());
    REQUIRE_FALSE(section.changed());
    const QSignalSpy changed{&section, &Pbox::Ui::AdminSection::changedChanged};
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    f.settle();
    REQUIRE(section.changed());
    REQUIRE(section.changedFields() == QStringList{QStringLiteral("camera.iso")});
    REQUIRE_FALSE(changed.isEmpty());
}

TEST_CASE("discard puts the camera back", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    auto &section = *camera.section();
    camera.refresh();
    f.settle();

    SECTION("to what it had when the event saves nothing")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.settle();
        section.discard();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
        REQUIRE(f.rig.camera_settings.desired.empty());
        REQUIRE(rowOf(camera, 0).value(QStringLiteral("value")).toString() == QStringLiteral("100"));
        // The draft goes too, so the next apply saves nothing.
        REQUIRE_FALSE(section.changed());
        section.apply();
        f.settle();
        REQUIRE(f.rig.controller.snapshot().event.camera.empty());
    }

    SECTION("to the saved value when there is one")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("200"));
        f.settle();
        section.apply();
        f.settle();
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.settle();
        section.discard();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "200"});
        REQUIRE(f.rig.camera_settings.desired.at("iso") == "200");
        REQUIRE_FALSE(section.changed());
    }

    SECTION("and leaves it alone when nothing was changed")
    {
        section.discard();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.empty());
    }
}

TEST_CASE("saving the camera stores its values with the event and nothing else", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    auto &section = *camera.section();
    camera.refresh();
    f.settle();
    f.admin.eventFields()->setCountdown(9);
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    f.settle();
    section.apply();
    f.settle();
    const auto snapshot = f.rig.controller.snapshot();
    REQUIRE(snapshot.event.camera.at("iso") == "400");
    REQUIRE(snapshot.event.countdown == std::chrono::seconds{3});
    REQUIRE_FALSE(section.changed());
    // The countdown stays a draft of its own page.
    REQUIRE(f.admin.eventFields()->countdown() == 9);
    REQUIRE(f.admin.eventFields()->timingSection()->changed());
    // The value is the event's now, so a discard leaves it on the camera.
    section.discard();
    f.settle();
    REQUIRE(f.rig.camera_settings.applied == Applied{{"iso", "400"}});
}

TEST_CASE("a value on its way to the camera holds back apply and discard", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    auto &section = *camera.section();
    camera.refresh();
    f.settle();
    const QSignalSpy busy{&section, &Pbox::Ui::AdminSection::busyChanged};

    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    REQUIRE(camera.writing());
    REQUIRE(section.busy());
    REQUIRE(busy.count() == 1);

    SECTION("a discard waits, so the answer cannot bring the value back afterwards")
    {
        section.discard();
        REQUIRE(f.rig.camera_settings.applied == Applied{{"iso", "400"}});
        f.settle();
        REQUIRE_FALSE(section.busy());
        REQUIRE(busy.count() == 2);
        section.discard();
        f.settle();
        section.apply();
        f.settle();
        REQUIRE(f.rig.controller.snapshot().event.camera.empty());
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
    }

    SECTION("an apply says so, because the value would be missing from what it saves")
    {
        section.apply();
        f.settle();
        REQUIRE(f.rig.controller.snapshot().event.camera.empty());
        REQUIRE_FALSE(section.problems().isEmpty());
        section.apply();
        f.settle();
        REQUIRE(f.rig.controller.snapshot().event.camera.at("iso") == "400");
        REQUIRE(section.problems().isEmpty());
    }

    SECTION("a second value waits too")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("200"));
        f.settle();
        REQUIRE(f.rig.camera_settings.applied == Applied{{"iso", "400"}});
    }
}

TEST_CASE("leaving Kamera while a value is on its way still asks", "[admin][camera][leave]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    auto &section = *camera.section();
    camera.refresh();
    f.settle();
    f.admin.setOpenSection(&section);
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    REQUIRE(camera.writing());
    REQUIRE_FALSE(f.admin.requestLeave());
    f.settle();
    REQUIRE_FALSE(camera.writing());
    REQUIRE(section.changed());
    REQUIRE_FALSE(f.admin.requestLeave());
}

TEST_CASE("a running change allows no new value", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    f.admin.eventFields()->setCountdown(5);
    f.admin.eventFields()->timingSection()->apply();
    REQUIRE(f.admin.busy());
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    camera.focusNow();
    f.settle();
    REQUIRE(f.rig.camera_settings.applied.empty());
    REQUIRE(f.rig.camera_settings.focuses == 0);
}

TEST_CASE("guests are never photographed with a value that was only tried", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();

    SECTION("locking puts the camera back and drops the value from the draft")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.settle();
        f.admin.lock();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
    }

    SECTION("also when the camera has not answered yet")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.admin.lock();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
    }

    SECTION("also when the menu opens again before the camera answers")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.admin.lock();
        f.admin.unlock(QString{});
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
    }

    SECTION("a saved value goes back to what is saved")
    {
        camera.apply(QStringLiteral("iso"), QStringLiteral("200"));
        f.settle();
        camera.section()->apply();
        f.settle();
        camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
        f.settle();
        f.admin.lock();
        f.settle();
        REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "200"});
        REQUIRE(f.rig.controller.snapshot().event.camera.at("iso") == "200");
        return;
    }

    // Nothing of it is left for the next apply.
    REQUIRE_FALSE(f.admin.busy());
    f.admin.unlock(QString{});
    REQUIRE_FALSE(camera.section()->changed());
    camera.section()->apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.camera.empty());
}

TEST_CASE("another event does not keep a value that was only tried", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    f.settle();
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
    f.settle();
    REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
    REQUIRE(f.rig.controller.snapshot().event.camera.empty());
}

TEST_CASE("values go back in the order the camera gets them on a connect", "[admin][camera]")
{
    AdminRig f;
    f.rig.camera_settings.settings = {
        {.id = "focusmode", .label = "Fokus", .value = "AF", .choices = {"AF", "MF"}},
        {.id = "iso", .label = "ISO", .value = "100", .choices = {"100", "400"}},
        {.id = "shutterspeed", .label = "Zeit", .value = "1/60", .choices = {"1/60", "1/125"}},
    };
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    for (const auto &[id, value] : Applied{{"shutterspeed", "1/125"}, {"focusmode", "MF"}, {"iso", "400"}})
    {
        camera.apply(QString::fromStdString(id), QString::fromStdString(value));
        f.settle();
    }
    f.rig.camera_settings.applied.clear();
    camera.section()->discard();
    f.settle();
    REQUIRE(f.rig.camera_settings.applied == Applied{{"focusmode", "AF"}, {"iso", "100"}, {"shutterspeed", "1/60"}});
}

TEST_CASE("a value given right after a discard remembers the right one to go back to", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    camera.apply(QStringLiteral("iso"), QStringLiteral("400"));
    f.settle();
    camera.section()->discard();
    f.settle();
    camera.apply(QStringLiteral("iso"), QStringLiteral("200"));
    f.settle();
    camera.section()->discard();
    f.settle();
    REQUIRE(f.rig.camera_settings.applied.back() == std::pair<std::string, std::string>{"iso", "100"});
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
    REQUIRE_FALSE(camera.section()->changed());
    camera.section()->apply();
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

TEST_CASE("the page follows a camera that goes and comes back", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    REQUIRE(camera.settings().size() == 2);

    f.rig.camera_settings.fail_reads = true;
    f.rig.camera.setHealth(Pbox::DeviceHealth::Error);
    f.settle();
    REQUIRE(camera.settings().isEmpty());
    REQUIRE_FALSE(camera.connected());
    REQUIRE(camera.problem() == QStringLiteral("Keine Kamera verbunden"));

    f.rig.camera_settings.fail_reads = false;
    f.rig.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.settle();
    REQUIRE(camera.settings().size() == 2);
    REQUIRE(camera.connected());
    REQUIRE(camera.problem().isEmpty());
}

TEST_CASE("a camera that comes back takes the old refusal with it", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    camera.refresh();
    f.settle();
    camera.apply(QStringLiteral("iso"), QStringLiteral("999"));
    f.settle();
    REQUIRE_FALSE(camera.problem().isEmpty());
    f.rig.camera.setHealth(Pbox::DeviceHealth::Error);
    f.settle();
    f.rig.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.settle();
    REQUIRE(camera.problem().isEmpty());
}

TEST_CASE("a locked menu does not ask the camera when its health changes", "[admin][camera]")
{
    AdminRig f;
    giveCameraSettings(f);
    auto &camera = *f.admin.camera();
    f.admin.lock();
    f.rig.camera.setHealth(Pbox::DeviceHealth::Error);
    f.settle();
    f.rig.camera.setHealth(Pbox::DeviceHealth::Ok);
    f.settle();
    REQUIRE(camera.settings().isEmpty());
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
    camera.section()->discard();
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

TEST_CASE("an admin that goes away during a camera write tells no one it is busy", "[admin][camera]")
{
    Pbox::Testing::ControllerRig rig;
    std::chrono::steady_clock::time_point now{};
    const auto settle = [&rig] {
        for (int turn = 0; turn < 10; ++turn)
        {
            rig.settle();
            QCoreApplication::processEvents();
        }
    };
    auto admin =
        std::make_unique<Pbox::Ui::AdminViewModel>(rig.controller, [&now] { return now; }, std::chrono::minutes{5});
    settle();
    admin->unlock(QString{});
    rig.camera_settings.settings = {
        {.id = "iso", .label = "ISO", .value = "100", .choices = {"100", "200", "400"}},
    };
    admin->camera()->refresh();
    settle();
    admin->camera()->apply(QStringLiteral("iso"), QStringLiteral("400"));
    REQUIRE(admin->camera()->writing());

    bool going{false};
    int calls_while_going{0};
    const auto count = [&] {
        if (going)
        {
            ++calls_while_going;
        }
    };
    QObject::connect(admin.get(), &Pbox::Ui::AdminViewModel::busyChanged, admin.get(), count);
    // The section goes with the camera page, so it is its own context.
    auto *section = admin->camera()->section();
    QObject::connect(section, &Pbox::Ui::AdminSection::changedChanged, section, count);
    QObject::connect(section, &Pbox::Ui::AdminSection::busyChanged, section, count);
    going = true;
    admin.reset();
    REQUIRE(calls_while_going == 0);

    settle();
    rig.shutDown();
    QCoreApplication::processEvents();
}

TEST_CASE("a camera that cannot keep photos says so", "[admin][camera]")
{
    AdminRig f;
    auto &camera = *f.admin.camera();
    REQUIRE_FALSE(camera.keepingFails());
    f.rig.camera_settings.photo_keeping = Pbox::PhotoKeeping::NotPossible;
    camera.refresh();
    f.settle();
    REQUIRE(camera.keepingFails());
    f.rig.camera_settings.photo_keeping = Pbox::PhotoKeeping::OnCard;
    camera.refresh();
    f.settle();
    REQUIRE_FALSE(camera.keepingFails());
}
