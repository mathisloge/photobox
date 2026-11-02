// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <memory>
#include <Pbox/Ui/AdminBoxModel.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <Pbox/Ui/DeviceStatusModel.hpp>
#include <Pbox/Ui/EspHomeModel.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"

using Pbox::EspHomeKind;
using Pbox::Testing::AdminRig;
using Pbox::Ui::AdminSessionModel;
using Pbox::Ui::EspHomeModel;

namespace
{
QString idOf(const EspHomeModel &model, int row)
{
    return model.data(model.index(row), EspHomeModel::DeviceIdRole).toString();
}

// A buzzer saved in the box and picked by the event's first session.
void savePickedBuzzer(AdminRig &f)
{
    auto &esphome = *f.admin.box()->esphome();
    esphome.add(0);
    REQUIRE(esphome.setData(esphome.index(0), QStringLiteral("http://buzzer.local"), EspHomeModel::UrlRole));
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QStringList{idOf(esphome, 0)}, AdminSessionModel::TriggersRole));
    f.admin.apply();
    f.settle();
}
} // namespace

TEST_CASE("a saved id cannot change", "[admin][esphome]")
{
    EspHomeModel model;
    model.setDevices({{.id = "buzzer-1", .kind = EspHomeKind::Buzzer, .url = "http://a.local"}});
    const auto row = model.index(0);
    REQUIRE(model.data(row, EspHomeModel::SavedRole).toBool());
    REQUIRE_FALSE(model.setData(row, QStringLiteral("anders"), EspHomeModel::DeviceIdRole));
    REQUIRE(idOf(model, 0) == QStringLiteral("buzzer-1"));
    // Its address may change, such as for a device that was flashed again.
    REQUIRE(model.setData(row, QStringLiteral("http://b.local"), EspHomeModel::UrlRole));
    REQUIRE(model.devices().front().url == "http://b.local");
}

TEST_CASE("a new buzzer gets the next free id", "[admin][esphome]")
{
    EspHomeModel model;
    model.setDevices({{.id = "buzzer-1", .kind = EspHomeKind::Buzzer, .url = "http://a.local"}});
    model.add(0);
    REQUIRE(idOf(model, 1) == QStringLiteral("buzzer-2"));
    REQUIRE_FALSE(model.data(model.index(1), EspHomeModel::SavedRole).toBool());
    model.add(1);
    REQUIRE(idOf(model, 2) == QStringLiteral("licht"));
    REQUIRE(model.data(model.index(2), EspHomeModel::KindRole).toInt() == 1);
    model.add(7);
    REQUIRE(model.rowCount() == 3);
    // A new device with a saved id would count as saved itself, so the id waits for the next apply.
    model.remove(0);
    model.add(0);
    REQUIRE(idOf(model, 2) == QStringLiteral("buzzer-3"));
    REQUIRE_FALSE(model.data(model.index(2), EspHomeModel::SavedRole).toBool());
}

TEST_CASE("a removed id is free again after the next apply", "[admin][esphome]")
{
    AdminRig f;
    savePickedBuzzer(f);
    auto &esphome = *f.admin.box()->esphome();
    esphome.remove(0);
    f.admin.apply();
    f.settle();
    esphome.add(0);
    REQUIRE(idOf(esphome, 0) == QStringLiteral("buzzer-1"));
    REQUIRE_FALSE(esphome.data(esphome.index(0), EspHomeModel::SavedRole).toBool());
}

TEST_CASE("a box has one light ring", "[admin][esphome]")
{
    EspHomeModel model;
    const QSignalSpy changed{&model, &EspHomeModel::hasLightChanged};
    model.add(1);
    REQUIRE(model.hasLight());
    REQUIRE(changed.count() == 1);
    model.add(1);
    REQUIRE(model.rowCount() == 1);
    model.remove(0);
    REQUIRE_FALSE(model.hasLight());
    REQUIRE(changed.count() == 2);
    model.setDevices({{.id = "licht", .kind = EspHomeKind::CameraLight, .url = "http://a.local"}});
    REQUIRE(model.hasLight());
    REQUIRE(changed.count() == 3);
}

TEST_CASE("a new device can be renamed until it is saved", "[admin][esphome]")
{
    EspHomeModel model;
    model.add(0);
    model.add(0);
    const QSignalSpy renamed{&model, &EspHomeModel::renamed};
    REQUIRE(model.setData(model.index(0), QStringLiteral("rot"), EspHomeModel::DeviceIdRole));
    REQUIRE(idOf(model, 0) == QStringLiteral("rot"));
    REQUIRE(renamed.count() == 1);
    // Two devices with one id would merge the sessions' buzzers for good.
    REQUIRE_FALSE(model.setData(model.index(0), QStringLiteral("buzzer-2"), EspHomeModel::DeviceIdRole));
    REQUIRE(idOf(model, 0) == QStringLiteral("rot"));
    REQUIRE(renamed.count() == 1);
}

TEST_CASE("an empty id or address is refused", "[admin][esphome]")
{
    EspHomeModel model;
    model.add(0);
    REQUIRE_FALSE(model.setData(model.index(0), QString{}, EspHomeModel::DeviceIdRole));
    REQUIRE_FALSE(model.setData(model.index(0), QString{}, EspHomeModel::UrlRole));
    REQUIRE(idOf(model, 0) == QStringLiteral("buzzer-1"));
    REQUIRE(model.devices().front().url == "http://");
}

TEST_CASE("sessions pick from the buzzers and not from the light ring", "[admin][esphome]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    const QSignalSpy changed{&box, &Pbox::Ui::AdminBoxModel::buzzerIdsChanged};
    box.esphome()->add(0);
    box.esphome()->add(1);
    REQUIRE(box.buzzerIds() == QStringList{QStringLiteral("buzzer-1")});
    REQUIRE(changed.count() == 1);
    // An address changes no id, so the page keeps its buttons.
    REQUIRE(box.esphome()->setData(box.esphome()->index(0), QStringLiteral("http://a.local"), EspHomeModel::UrlRole));
    REQUIRE(changed.count() == 1);
}

TEST_CASE("devices apply with the next Apply and keep their ids from then on", "[admin][esphome]")
{
    AdminRig f;
    savePickedBuzzer(f);
    REQUIRE(f.admin.fieldProblems().isEmpty());
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.esphome.size() == 1);
    REQUIRE(saved.box.esphome.front().url == "http://buzzer.local");
    REQUIRE(saved.event.sessions.front().triggers == std::vector<std::string>{"buzzer-1"});
    auto &esphome = *f.admin.box()->esphome();
    REQUIRE(esphome.data(esphome.index(0), EspHomeModel::SavedRole).toBool());
}

TEST_CASE("removing a buzzer drops it from every session's triggers on apply", "[admin][esphome]")
{
    AdminRig f;
    savePickedBuzzer(f);
    f.admin.box()->esphome()->remove(0);
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::TriggersRole).toStringList().isEmpty());
    f.admin.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.esphome.empty());
    REQUIRE(saved.event.sessions.front().triggers.empty());
}

TEST_CASE("discarding brings a removed buzzer back with its sessions", "[admin][esphome]")
{
    AdminRig f;
    savePickedBuzzer(f);
    f.admin.box()->esphome()->remove(0);
    f.admin.discard();
    REQUIRE(f.admin.box()->esphome()->rowCount() == 1);
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::TriggersRole).toStringList() ==
            QStringList{QStringLiteral("buzzer-1")});
}

TEST_CASE("a session follows a buzzer renamed before it is saved", "[admin][esphome]")
{
    AdminRig f;
    auto &esphome = *f.admin.box()->esphome();
    esphome.add(0);
    auto &sessions = *f.admin.sessions();
    REQUIRE(
        sessions.setData(sessions.index(0), QStringList{QStringLiteral("buzzer-1")}, AdminSessionModel::TriggersRole));
    REQUIRE(esphome.setData(esphome.index(0), QStringLiteral("rot"), EspHomeModel::DeviceIdRole));
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::TriggersRole).toStringList() ==
            QStringList{QStringLiteral("rot")});
}

TEST_CASE("a device's problem goes with its row", "[admin][esphome]")
{
    AdminRig f;
    auto &esphome = *f.admin.box()->esphome();
    esphome.add(0);
    f.admin.apply();
    f.settle();
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("esphome[0].url")).isEmpty());
    esphome.remove(0);
    REQUIRE(f.admin.problemFor(QStringLiteral("esphome[0].url")).isEmpty());
}

TEST_CASE("a trigger's problem goes when the session's buzzers change", "[admin][esphome]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    sessions.add();
    const QStringList both{QStringLiteral("buzzer-1")};
    REQUIRE(sessions.setData(sessions.index(0), both, AdminSessionModel::TriggersRole));
    REQUIRE(sessions.setData(sessions.index(1), both, AdminSessionModel::TriggersRole));
    f.admin.apply();
    f.settle();
    const auto field = QStringLiteral("sessions[1].triggers[0]");
    REQUIRE_FALSE(f.admin.problemFor(field).isEmpty());
    REQUIRE(sessions.setData(sessions.index(1), QStringList{}, AdminSessionModel::TriggersRole));
    REQUIRE(f.admin.problemFor(field).isEmpty());
}

// The page writes a JavaScript list through the delegate's model object, which is not what the C++ tests hand over.
TEST_CASE("a session's buzzers written from QML arrive as ids", "[admin][esphome]")
{
    AdminSessionModel sessions;
    sessions.setSessions({{.id = "single", .name = "Einzelfoto"}});
    QQmlEngine engine;
    QQmlComponent component{&engine};
    component.setData(R"(
        import QtQml
        import QtQml.Models
        Instantiator {
            delegate: QtObject {
                required property var model
                Component.onCompleted: model.triggers = ["buzzer-1", "buzzer-2"]
            }
        })",
                      {});
    INFO(component.errorString().toStdString());
    const std::unique_ptr<QObject> root{
        component.createWithInitialProperties({{"model", QVariant::fromValue(&sessions)}})};
    REQUIRE(root != nullptr);
    REQUIRE(sessions.sessions().front().triggers == std::vector<std::string>{"buzzer-1", "buzzer-2"});
}

// The pages read the role as a list, count it and see it change, which a stub model cannot show.
TEST_CASE("a delegate reads a session's buzzers as a list", "[admin][esphome]")
{
    AdminSessionModel sessions;
    sessions.setSessions({{.id = "single", .name = "Einzelfoto", .triggers = {"buzzer-1", "buzzer-2"}}});
    QQmlEngine engine;
    QQmlComponent component{&engine};
    component.setData(R"(
        import QtQml
        import QtQml.Models
        Instantiator {
            delegate: QtObject {
                id: row
                required property var model
                readonly property int read: Array.from(row.model.triggers).length
                readonly property var lines: Instantiator {
                    model: row.model.triggers
                    delegate: QtObject {}
                }
            }
        })",
                      {});
    INFO(component.errorString().toStdString());
    const std::unique_ptr<QObject> root{
        component.createWithInitialProperties({{"model", QVariant::fromValue(&sessions)}})};
    REQUIRE(root != nullptr);
    const auto *row = root->property("object").value<QObject *>();
    REQUIRE(row != nullptr);
    REQUIRE(row->property("read").toInt() == 2);
    REQUIRE(row->property("lines").value<QObject *>()->property("count").toInt() == 2);
    sessions.dropTrigger("buzzer-1");
    REQUIRE(row->property("read").toInt() == 1);
    REQUIRE(row->property("lines").value<QObject *>()->property("count").toInt() == 1);
}

TEST_CASE("the status gives each buzzer's and light ring's health by id", "[admin][esphome]")
{
    Pbox::Ui::DeviceStatusModel status;
    const QSignalSpy changed{&status, &Pbox::Ui::DeviceStatusModel::peripheralHealthChanged};
    status.setRows({{.name = "camera", .kind = Pbox::DeviceKind::Camera, .health = Pbox::DeviceHealth::Ok},
                    {.name = "buzzer-1", .kind = Pbox::DeviceKind::Buzzer, .health = Pbox::DeviceHealth::Ok},
                    {.name = "licht", .kind = Pbox::DeviceKind::CameraLight, .health = Pbox::DeviceHealth::Error}});
    REQUIRE(changed.count() == 1);
    const auto health = status.peripheralHealth();
    REQUIRE(health.size() == 2);
    REQUIRE(health.value(QStringLiteral("buzzer-1")).toInt() == 1);
    REQUIRE(health.value(QStringLiteral("licht")).toInt() == 2);
    // A report that changes nothing for them stays quiet, so the page does not redo its rows.
    status.setRows({{.name = "camera", .kind = Pbox::DeviceKind::Camera, .health = Pbox::DeviceHealth::Error},
                    {.name = "buzzer-1", .kind = Pbox::DeviceKind::Buzzer, .health = Pbox::DeviceHealth::Ok},
                    {.name = "licht", .kind = Pbox::DeviceKind::CameraLight, .health = Pbox::DeviceHealth::Error}});
    REQUIRE(changed.count() == 1);
}
