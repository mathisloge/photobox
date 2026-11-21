// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <memory>
#include <Pbox/Ui/AdminBoxModel.hpp>
#include <Pbox/Ui/AdminSection.hpp>
#include <Pbox/Ui/AdminSessionModel.hpp>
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
    f.admin.box()->buzzerSection()->apply();
    f.settle();
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QStringList{idOf(esphome, 0)}, AdminSessionModel::TriggersRole));
    auto &session = *sessions.sessionSection();
    session.setSessionId(QStringLiteral("single"));
    session.apply();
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
    // A new device with a saved id would count as saved itself, so the id waits until the page saves.
    model.remove(0);
    model.add(0);
    REQUIRE(idOf(model, 2) == QStringLiteral("buzzer-3"));
    REQUIRE_FALSE(model.data(model.index(2), EspHomeModel::SavedRole).toBool());
}

TEST_CASE("a removed id is free again once its page's section saved", "[admin][esphome]")
{
    AdminRig f;
    savePickedBuzzer(f);
    auto &esphome = *f.admin.box()->esphome();
    esphome.remove(0);
    f.admin.box()->buzzerSection()->apply();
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
    REQUIRE(model.setData(model.index(0), QStringLiteral("rot"), EspHomeModel::DeviceIdRole));
    REQUIRE(idOf(model, 0) == QStringLiteral("rot"));
    // Two devices with one id would merge the sessions' buzzers for good.
    REQUIRE_FALSE(model.setData(model.index(0), QStringLiteral("buzzer-2"), EspHomeModel::DeviceIdRole));
    REQUIRE(idOf(model, 0) == QStringLiteral("rot"));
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

TEST_CASE("devices are saved once their page's section saves them and keep their ids from then on", "[admin][esphome]")
{
    AdminRig f;
    savePickedBuzzer(f);
    REQUIRE(f.admin.box()->buzzerSection()->fieldProblems().isEmpty());
    REQUIRE(f.admin.sessions()->sessionSection()->fieldProblems().isEmpty());
    REQUIRE(f.admin.fieldProblems().isEmpty());
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.esphome.size() == 1);
    REQUIRE(saved.box.esphome.front().url == "http://buzzer.local");
    REQUIRE(saved.event.sessions.front().triggers == std::vector<std::string>{"buzzer-1"});
    auto &esphome = *f.admin.box()->esphome();
    REQUIRE(esphome.data(esphome.index(0), EspHomeModel::SavedRole).toBool());
}

TEST_CASE("discarding brings a removed buzzer back", "[admin][esphome]")
{
    AdminRig f;
    savePickedBuzzer(f);
    f.admin.box()->esphome()->remove(0);
    f.admin.box()->buzzerSection()->discard();
    REQUIRE(f.admin.box()->esphome()->rowCount() == 1);
    REQUIRE(idOf(*f.admin.box()->esphome(), 0) == QStringLiteral("buzzer-1"));
}

TEST_CASE("the sessions that use a buzzer are named", "[admin][esphome]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    sessions.setSessions({{.id = "a", .name = "Foto", .triggers = {"buzzer-1"}},
                          {.id = "b", .name = "GIF", .triggers = {"buzzer-2"}},
                          {.id = "c", .name = "Mix", .triggers = {"buzzer-2", "buzzer-1"}}});
    REQUIRE(sessions.sessionsUsing(QStringLiteral("buzzer-1")) ==
            QStringList{QStringLiteral("Foto"), QStringLiteral("Mix")});
    REQUIRE(sessions.sessionsUsing(QStringLiteral("nope")).isEmpty());
}

TEST_CASE("a device's problem goes with its row", "[admin][esphome]")
{
    AdminRig f;
    auto &esphome = *f.admin.box()->esphome();
    esphome.add(0);
    auto &section = *f.admin.box()->buzzerSection();
    section.apply();
    f.settle();
    REQUIRE(section.fieldProblems().contains(QStringLiteral("esphome[0].url")));
    esphome.remove(0);
    REQUIRE_FALSE(section.fieldProblems().contains(QStringLiteral("esphome[0].url")));
}

TEST_CASE("a trigger's problem goes when the session's buzzers change", "[admin][esphome]")
{
    // The first session already starts with the buzzer, so the second one's page asks for it twice.
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(root / "box.json", R"({"current_event": "fest"})");
        Pbox::Testing::writeText(root / "events" / "fest" / "event.json",
                                 R"({"name": "Fest", "sessions": [{"id": "a", "name": "A", "triggers": ["buzzer-1"]},)"
                                 R"( {"id": "b", "name": "B"}]})");
    }};
    auto &sessions = *f.admin.sessions();
    REQUIRE(
        sessions.setData(sessions.index(1), QStringList{QStringLiteral("buzzer-1")}, AdminSessionModel::TriggersRole));
    auto &section = *sessions.sessionSection();
    section.setSessionId(QStringLiteral("b"));
    f.admin.setOpenSection(&section);
    section.apply();
    f.settle();
    const auto field = QStringLiteral("sessions[1].triggers[0]");
    REQUIRE(section.fieldProblems().contains(field));
    REQUIRE(sessions.setData(sessions.index(1), QStringList{}, AdminSessionModel::TriggersRole));
    REQUIRE_FALSE(section.fieldProblems().contains(field));
}

// The page writes a JavaScript list through the delegate's model object, which is not what the C++ tests hand over.
TEST_CASE("a session's buzzers written from QML arrive as ids", "[admin][esphome]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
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
        component.createWithInitialProperties({{"model", QVariant::fromValue(f.admin.sessions())}})};
    REQUIRE(root != nullptr);
    REQUIRE(sessions.sessions().front().triggers == std::vector<std::string>{"buzzer-1", "buzzer-2"});
}

// The pages read the role as a list, count it and see it change, which a stub model cannot show.
TEST_CASE("a delegate reads a session's buzzers as a list", "[admin][esphome]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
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
        component.createWithInitialProperties({{"model", QVariant::fromValue(f.admin.sessions())}})};
    REQUIRE(root != nullptr);
    const auto *row = root->property("object").value<QObject *>();
    REQUIRE(row != nullptr);
    REQUIRE(row->property("read").toInt() == 2);
    REQUIRE(row->property("lines").value<QObject *>()->property("count").toInt() == 2);
    REQUIRE(
        sessions.setData(sessions.index(0), QStringList{QStringLiteral("buzzer-2")}, AdminSessionModel::TriggersRole));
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
