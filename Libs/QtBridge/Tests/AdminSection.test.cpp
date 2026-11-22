// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QColor>
#include <QSignalSpy>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <Pbox/Ui/AdminSection.hpp>
#include <Pbox/Ui/AdminSessionModel.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <Pbox/Ui/EspHomeModel.hpp>
#include <Pbox/Ui/StorageTargetModel.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"

using namespace std::chrono_literals;
using Pbox::Testing::AdminRig;
using Pbox::Ui::AdminSection;
using Pbox::Ui::AdminSessionModel;
using Pbox::Ui::AdminViewModel;
using Pbox::Ui::EspHomeModel;
using Pbox::Ui::StorageTargetModel;

namespace
{
// Whether one of the problems, each a map, names this field.
bool namesField(const QVariantList &problems, const QString &field)
{
    return std::ranges::any_of(problems, [&field](const QVariant &problem) {
        return problem.toMap().value(QStringLiteral("field")).toString() == field;
    });
}

bool saysMessage(const QVariantList &problems, const QString &message)
{
    return std::ranges::any_of(problems, [&message](const QVariant &problem) {
        return problem.toMap().value(QStringLiteral("message")).toString() == message;
    });
}

void editPrinter(AdminRig &f)
{
    f.admin.box()->setPrinterEnabled(true);
    f.admin.box()->setPrinterDestination(QStringLiteral("selphy"));
}

// A new target with an address that validates.
void addTarget(AdminRig &f, const QString &url)
{
    auto &storage = *f.admin.box()->storage();
    storage.add();
    const auto row = storage.index(storage.rowCount() - 1);
    REQUIRE(storage.setData(row, url, StorageTargetModel::UrlRole));
    REQUIRE(storage.setData(row, QStringLiteral("anna"), StorageTargetModel::UserRole));
    REQUIRE(storage.setData(row, QStringLiteral("secret"), StorageTargetModel::PasswordRole));
}
} // namespace

TEST_CASE("the printer section is changed after an edit and unchanged after a discard", "[admin][section]")
{
    AdminRig f;
    auto &section = *f.admin.box()->printerSection();
    const bool saved_enabled = f.admin.box()->printerEnabled();
    REQUIRE_FALSE(section.changed());
    editPrinter(f);
    REQUIRE(section.changed());
    REQUIRE(section.changedFields().contains(QStringLiteral("printer.destination")));
    section.discard();
    REQUIRE_FALSE(section.changed());
    REQUIRE(f.admin.box()->printerEnabled() == saved_enabled);
}

TEST_CASE("a printer save writes only the printer", "[admin][section]")
{
    AdminRig f;
    const auto wifi_before = f.rig.controller.snapshot().box.wifi;
    f.admin.eventFields()->setCountdown(9);
    f.admin.box()->setWifiEnabled(true);
    f.admin.box()->setWifiSsid(QStringLiteral("Edited"));
    editPrinter(f);
    auto &section = *f.admin.box()->printerSection();
    section.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.printer.has_value());
    REQUIRE(saved.box.printer->destination == "selphy");
    REQUIRE(saved.box.wifi == wifi_before);
    REQUIRE(saved.event.countdown == 3s);
    // The other pages' edits stay drafts.
    REQUIRE(f.admin.eventFields()->countdown() == 9);
    REQUIRE(f.admin.box()->wifiSsid() == QStringLiteral("Edited"));
    REQUIRE_FALSE(section.changed());
}

TEST_CASE("a refused printer save keeps the draft and shows its problems", "[admin][section]")
{
    AdminRig f;
    f.admin.box()->setPrinterEnabled(true);
    f.admin.box()->setPrinterDestination(QString{});
    auto &section = *f.admin.box()->printerSection();
    section.apply();
    f.settle();
    REQUIRE(namesField(section.problems(), QStringLiteral("printer.destination")));
    REQUIRE(section.changed());
    REQUIRE(f.admin.box()->printerDestination().isEmpty());
}

TEST_CASE("a section says while its own save runs", "[admin][section]")
{
    AdminRig f;
    auto &printer = *f.admin.box()->printerSection();
    auto &storage = *f.admin.box()->storageSection();
    QSignalSpy saving{&printer, &AdminSection::savingChanged};
    editPrinter(f);
    printer.apply();
    REQUIRE(printer.saving());
    REQUIRE(saving.count() == 1);
    // Another page's bar must not say that its save waits.
    REQUIRE_FALSE(storage.saving());
    f.settle();
    REQUIRE_FALSE(printer.saving());
    REQUIRE(saving.count() == 2);
}

TEST_CASE("a save is refused while another runs", "[admin][section]")
{
    AdminRig f;
    f.startGuestSession();
    editPrinter(f);
    auto &section = *f.admin.box()->printerSection();
    // A box save builds the devices again, so it waits for the guests.
    section.apply();
    f.settle();
    REQUIRE(f.admin.busy());
    section.apply();
    REQUIRE(saysMessage(section.problems(),
                        QStringLiteral("another change is still being applied, try again once it is done")));
    REQUIRE(section.busy());
}

TEST_CASE("the tick makes a broken box.json savable without an edit", "[admin][section]")
{
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(root / "box.json",
                                 R"({"admin_pin": "2468", "phone_download": {"address": "ftp://x"}})");
    }};
    REQUIRE(f.admin.unlock(QStringLiteral("2468")));
    REQUIRE(f.admin.boxBroken());
    auto &section = *f.admin.box()->printerSection();
    REQUIRE_FALSE(section.changed());
    f.admin.setReplaceBroken(true);
    REQUIRE(section.changed());
    section.apply();
    f.settle();
    REQUIRE_FALSE(f.admin.boxBroken());
    REQUIRE(f.rig.controller.snapshot().box.admin_pin == "2468");
}

TEST_CASE("ticking the replacement tells the sections", "[admin][section]")
{
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(root / "box.json", R"({"phone_download": {"address": "ftp://x"}})");
    }};
    REQUIRE(f.admin.boxBroken());
    QSignalSpy changed{f.admin.box()->printerSection(), &AdminSection::changedChanged};
    f.admin.setReplaceBroken(true);
    REQUIRE(changed.count() >= 1);
}

TEST_CASE("a section save clears the menu's last change problems", "[admin][section]")
{
    AdminRig f;
    f.admin.setPin(QStringLiteral("12"));
    f.settle();
    REQUIRE(namesField(f.admin.problems(), QStringLiteral("admin_pin")));
    editPrinter(f);
    f.admin.box()->printerSection()->apply();
    REQUIRE(f.admin.busy());
    REQUIRE_FALSE(namesField(f.admin.problems(), QStringLiteral("admin_pin")));
}

TEST_CASE("the lock clears the last change's problems", "[admin][section]")
{
    AdminRig f;
    f.admin.setPin(QStringLiteral("12"));
    f.settle();
    REQUIRE(namesField(f.admin.problems(), QStringLiteral("admin_pin")));
    f.admin.lock();
    REQUIRE_FALSE(namesField(f.admin.problems(), QStringLiteral("admin_pin")));
}

TEST_CASE("a storage save writes only the targets", "[admin][section]")
{
    AdminRig f;
    addTarget(f, QStringLiteral("https://cloud.example.org/dav"));
    f.admin.box()->setWifiEnabled(true);
    f.admin.box()->setWifiSsid(QStringLiteral("Edited"));
    f.admin.box()->storageSection()->apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.storage.size() == 1);
    REQUIRE_FALSE(saved.box.wifi.has_value());
    REQUIRE(f.admin.box()->wifiEnabled());
    REQUIRE(f.admin.box()->wifiSsid() == QStringLiteral("Edited"));
    REQUIRE(f.admin.box()->networkSection()->changed());
    REQUIRE_FALSE(f.admin.box()->storageSection()->changed());
}

TEST_CASE("a network save writes only Wi-Fi and the download", "[admin][section]")
{
    AdminRig f;
    addTarget(f, QStringLiteral("https://cloud.example.org/dav"));
    f.admin.box()->setWifiEnabled(true);
    f.admin.box()->setWifiSsid(QStringLiteral("Photobox"));
    f.admin.box()->setDownloadEnabled(true);
    f.admin.box()->setDownloadAddress(QStringLiteral("http://192.168.4.1:8080"));
    f.admin.box()->networkSection()->apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.wifi.has_value());
    REQUIRE(saved.box.phone_download.has_value());
    REQUIRE(saved.box.storage.empty());
    REQUIRE(f.admin.box()->storage()->rowCount() == 1);
    REQUIRE(f.admin.box()->storageSection()->changed());
    REQUIRE_FALSE(f.admin.box()->networkSection()->changed());
}

TEST_CASE("the Box page saves keeping photos without rebuilding the devices", "[admin][section]")
{
    AdminRig f;
    const auto built = f.rig.fakes.built.size();
    f.admin.box()->setKeepPhotosOnCamera(true);
    auto &section = *f.admin.box()->boxSection();
    REQUIRE(section.changedFields().contains(QStringLiteral("keep_photos_on_camera")));
    section.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().box.keep_photos_on_camera);
    REQUIRE(f.rig.fakes.built.size() == built);
    REQUIRE_FALSE(section.waitsForGuests());
    REQUIRE_FALSE(section.changed());
}

TEST_CASE("a discard brings back the files' row problems", "[admin][section]")
{
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(
            root / "box.json",
            R"({"storage": [{"id": "cloud", "webdav": {"url": "cloud.example.org", "user": "", "password": ""}}]})");
    }};
    const auto field = QStringLiteral("storage[0].webdav.url");
    REQUIRE(namesField(f.admin.problems(), field));
    // A box.json with mistakes runs on defaults, so there is no row to remove. A row added by hand shifts the rows too.
    REQUIRE(f.admin.boxBroken());
    f.admin.box()->storage()->add();
    REQUIRE_FALSE(namesField(f.admin.problems(), field));
    f.admin.box()->storageSection()->discard();
    REQUIRE(namesField(f.admin.problems(), field));
}

TEST_CASE("a storage save's row problem goes when the rows shift", "[admin][section]")
{
    AdminRig f;
    addTarget(f, QStringLiteral("https://cloud.example.org/dav"));
    f.admin.box()->storage()->add();
    auto &section = *f.admin.box()->storageSection();
    section.apply();
    f.settle();
    REQUIRE(namesField(section.problems(), QStringLiteral("storage[1].webdav.url")));
    f.admin.box()->storage()->remove(0);
    REQUIRE(section.problems().isEmpty());
}

TEST_CASE("while one page's save waits, another page's save is refused", "[admin][section]")
{
    AdminRig f;
    f.startGuestSession();
    addTarget(f, QStringLiteral("https://cloud.example.org/dav"));
    f.admin.box()->storageSection()->apply();
    f.settle();
    REQUIRE(f.admin.busy());
    editPrinter(f);
    auto &printer = *f.admin.box()->printerSection();
    printer.apply();
    REQUIRE(saysMessage(printer.problems(),
                        QStringLiteral("another change is still being applied, try again once it is done")));
    REQUIRE(printer.busy());
    REQUIRE(f.admin.box()->storageSection()->busy());
    f.finishGuestSession();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.storage.size() == 1);
    REQUIRE_FALSE(saved.box.printer.has_value());
}

TEST_CASE("a buzzer save leaves the sessions' picks alone", "[admin][section]")
{
    AdminRig f;
    auto &esphome = *f.admin.box()->esphome();
    esphome.add(0);
    REQUIRE(esphome.setData(esphome.index(0), QStringLiteral("http://buzzer.local"), EspHomeModel::UrlRole));
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QStringLiteral("Foto"), AdminSessionModel::NameRole));
    REQUIRE(
        sessions.setData(sessions.index(0), QStringList{QStringLiteral("buzzer-1")}, AdminSessionModel::TriggersRole));
    f.admin.box()->buzzerSection()->apply();
    f.settle();
    auto &session = *sessions.sessionSection();
    session.setSessionId(QStringLiteral("single"));
    session.apply();
    f.settle();
    const auto before = f.rig.controller.snapshot();
    REQUIRE(before.box.esphome.size() == 1);
    REQUIRE(before.event.sessions.front().triggers == std::vector<std::string>{"buzzer-1"});

    esphome.remove(0);
    f.admin.box()->buzzerSection()->apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.event == before.event);
    REQUIRE(saved.box.esphome.empty());
    REQUIRE(sessions.sessions().front().triggers == std::vector<std::string>{"buzzer-1"});
}

TEST_CASE("a buzzer save's row problem goes when the rows shift", "[admin][section]")
{
    AdminRig f;
    auto &esphome = *f.admin.box()->esphome();
    esphome.add(0);
    esphome.add(0);
    REQUIRE(esphome.setData(esphome.index(0), QStringLiteral("http://buzzer.local"), EspHomeModel::UrlRole));
    auto &section = *f.admin.box()->buzzerSection();
    section.apply();
    f.settle();
    REQUIRE(namesField(section.problems(), QStringLiteral("esphome[1].url")));
    esphome.remove(0);
    REQUIRE(section.problems().isEmpty());
}

TEST_CASE("an Ablauf save leaves an unsaved name alone", "[admin][section]")
{
    AdminRig f;
    auto &event = *f.admin.eventFields();
    const auto saved_name = f.rig.controller.snapshot().event.name;
    event.setName(QStringLiteral("Neu"));
    event.setCountdown(9);
    auto &section = *event.timingSection();
    REQUIRE(section.waitsForGuests());
    REQUIRE(section.changedFields() == QStringList{QStringLiteral("countdown")});
    section.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().event;
    REQUIRE(saved.countdown == 9s);
    REQUIRE(saved.name == saved_name);
    REQUIRE(event.name() == QStringLiteral("Neu"));
    REQUIRE(event.detailsSection()->changed());
    REQUIRE_FALSE(section.changed());
}

TEST_CASE("a look save writes only the theme", "[admin][section]")
{
    AdminRig f;
    auto &event = *f.admin.eventFields();
    const auto before = f.rig.controller.snapshot().event;
    event.setName(QStringLiteral("Neu"));
    event.setCountdown(9);
    event.setPaperColor(QColor{0x11, 0x22, 0x33});
    event.setTitleFont(QStringLiteral("fonts/schoen.ttf"));
    auto &section = *event.lookSection();
    REQUIRE(section.waitsForGuests());
    REQUIRE(section.changedFields() == QStringList{QStringLiteral("theme.paper"), QStringLiteral("theme.title_font")});
    section.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().event;
    REQUIRE(saved.theme.paper.rgb == 0x112233);
    REQUIRE(saved.theme.title_font == std::filesystem::path{"fonts/schoen.ttf"});
    REQUIRE(saved.name == before.name);
    REQUIRE(saved.countdown == before.countdown);
    // The other pages' edits stay drafts.
    REQUIRE(event.name() == QStringLiteral("Neu"));
    REQUIRE(event.countdown() == 9);
    REQUIRE_FALSE(section.changed());
    REQUIRE(event.timingSection()->changed());
}

TEST_CASE("a date that does not parse keeps the Event page from saving", "[admin][section]")
{
    AdminRig f;
    auto &event = *f.admin.eventFields();
    auto &section = *event.detailsSection();
    f.admin.setOpenSection(&section);
    event.setDate(QStringLiteral("2026-13-40"));
    REQUIRE(section.changed());
    REQUIRE(section.changedFields().contains(QStringLiteral("date")));
    const auto before = f.rig.controller.snapshot().event;
    section.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event == before);
    REQUIRE(namesField(section.problems(), QStringLiteral("date")));
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(2);
    f.settle();
    REQUIRE(allowed.count() == 0);
    REQUIRE(f.rig.controller.snapshot().event == before);
}

namespace
{
// An event with two saved sessions, so a session's place and its neighbour can be told apart.
void twoSessions(const std::filesystem::path &root)
{
    Pbox::Testing::writeText(root / "box.json", R"({"current_event": "fest"})");
    Pbox::Testing::writeText(root / "events" / "fest" / "event.json",
                             R"({"name": "Fest", "sessions": [{"id": "a", "name": "A"}, {"id": "b", "name": "B"}]})");
}

std::string nameOf(const AdminSessionModel &sessions, int row)
{
    return sessions.data(sessions.index(row), AdminSessionModel::NameRole).toString().toStdString();
}
} // namespace

TEST_CASE("a session page saves only its session", "[admin][section][sessions]")
{
    AdminRig f{twoSessions};
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QStringLiteral("A2"), AdminSessionModel::NameRole));
    REQUIRE(sessions.setData(sessions.index(1), QStringLiteral("B2"), AdminSessionModel::NameRole));
    auto &section = *sessions.sessionSection();
    section.setSessionId(QStringLiteral("a"));
    REQUIRE(section.waitsForGuests());
    REQUIRE(section.changedFields() == QStringList{QStringLiteral("sessions[0].name")});
    section.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().event.sessions;
    REQUIRE(saved.size() == 2);
    REQUIRE(saved[0].name == "A2");
    REQUIRE(saved[1].name == "B");
    // The other session's edit stays a draft.
    REQUIRE(nameOf(sessions, 1) == "B2");
    REQUIRE_FALSE(section.changed());
}

TEST_CASE("a move saves the order at once and keeps the saved fields", "[admin][section][sessions]")
{
    AdminRig f{twoSessions};
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(1), QStringLiteral("B2"), AdminSessionModel::NameRole));
    auto &list = *sessions.listSection();
    REQUIRE(list.label() == QStringLiteral("Sessions"));
    sessions.move(1, 0);
    f.settle();
    const auto saved = f.rig.controller.snapshot().event.sessions;
    REQUIRE(saved.size() == 2);
    REQUIRE(saved[0].id == "b");
    REQUIRE(saved[0].name == "B");
    REQUIRE(saved[1].id == "a");
    REQUIRE(nameOf(sessions, 0) == "B2");
    REQUIRE_FALSE(list.changed());
    // The name is the session page's to save.
    auto &session = *sessions.sessionSection();
    session.setSessionId(QStringLiteral("b"));
    REQUIRE(session.changedFields() == QStringList{QStringLiteral("sessions[0].name")});
}

TEST_CASE("a removal saves at once", "[admin][section][sessions]")
{
    AdminRig f{twoSessions};
    auto &sessions = *f.admin.sessions();
    sessions.remove(0);
    f.settle();
    const auto saved = f.rig.controller.snapshot().event.sessions;
    REQUIRE(saved.size() == 1);
    REQUIRE(saved[0].id == "b");
    REQUIRE(sessions.rowCount() == 1);
    REQUIRE_FALSE(sessions.listSection()->changed());
}

TEST_CASE("a move that cannot be saved now goes back and says why", "[admin][section][sessions]")
{
    AdminRig f{twoSessions};
    auto &sessions = *f.admin.sessions();
    f.admin.setPin(QStringLiteral("2468"));
    REQUIRE(f.admin.busy());
    sessions.move(1, 0);
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::SessionIdRole).toString() == QStringLiteral("a"));
    REQUIRE_FALSE(sessions.listSection()->changed());
    REQUIRE(saysMessage(sessions.listSection()->problems(),
                        QStringLiteral("another change is still being applied, try again once it is done")));
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.sessions[0].id == "a");
}

TEST_CASE("a new session is a draft on its own page until that page saves it", "[admin][section][sessions]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    const auto id = sessions.add();
    REQUIRE(id == QStringLiteral("session-1"));
    REQUIRE(sessions.rowCount() == 2);
    REQUIRE(nameOf(sessions, 1) == "Neue Session");
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.sessions.size() == 1);
    auto &section = *sessions.sessionSection();
    section.setSessionId(id);
    REQUIRE(section.label() == QStringLiteral("Session „Neue Session“"));
    // Unsaved as a whole, so leaving its page asks.
    REQUIRE(section.changed());
    REQUIRE(section.changedFields() == QStringList{QStringLiteral("sessions[1]")});
    REQUIRE(sessions.setData(sessions.index(1), QStringLiteral("Gruppe"), AdminSessionModel::NameRole));
    REQUIRE(sessions.setData(sessions.index(1), 2, AdminSessionModel::PrintModeRole));
    section.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().event.sessions;
    REQUIRE(saved.size() == 2);
    REQUIRE(saved[1].id == "session-1");
    REQUIRE(saved[1].name == "Gruppe");
    REQUIRE(saved[1].print == Pbox::PrintMode::Always);
    REQUIRE_FALSE(section.changed());
    REQUIRE_FALSE(sessions.listSection()->changed());
    // Saved now, so it carries its saved name.
    REQUIRE(section.label() == QStringLiteral("Session „Gruppe“"));
}

TEST_CASE("Verwerfen on a new session's page drops the session", "[admin][section][sessions]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    auto &section = *sessions.sessionSection();
    section.setSessionId(sessions.add());
    f.admin.setOpenSection(&section);
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(1);
    REQUIRE(allowed.count() == 1);
    REQUIRE(sessions.rowCount() == 1);
    REQUIRE_FALSE(sessions.listSection()->changed());
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.sessions.size() == 1);
}

TEST_CASE("the lock drops a new session that was never saved", "[admin][section][sessions]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    auto &section = *sessions.sessionSection();
    section.setSessionId(sessions.add());
    f.admin.setOpenSection(&section);
    f.admin.lock();
    REQUIRE(sessions.rowCount() == 1);
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.sessions.size() == 1);
}

TEST_CASE("the tick to replace a broken event leaves the session list unchanged", "[admin][section][sessions]")
{
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(root / "box.json", R"({"current_event": "fest"})");
        Pbox::Testing::writeText(root / "events" / "fest" / "event.json", R"({"name": "Fest", "countdown": "x"})");
    }};
    REQUIRE(f.admin.eventBroken());
    f.admin.setReplaceBroken(true);
    // The list saves at once and has no bar to save the tick with, so leaving it must not ask.
    REQUIRE_FALSE(f.admin.sessions()->listSection()->changed());
    f.admin.setOpenSection(f.admin.sessions()->listSection());
    REQUIRE(f.admin.requestLeave());
    // A page with a save bar still offers to replace the file.
    REQUIRE(f.admin.eventFields()->timingSection()->changed());
}

TEST_CASE("a session section without an id is never changed", "[admin][section][sessions]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QStringLiteral("Anders"), AdminSessionModel::NameRole));
    auto &section = *sessions.sessionSection();
    REQUIRE(section.sessionId().isEmpty());
    REQUIRE_FALSE(section.changed());
    REQUIRE(section.changedFields().isEmpty());
    QSignalSpy changed{&section, &AdminSection::changedChanged};
    section.setSessionId(QStringLiteral("single"));
    REQUIRE(changed.count() >= 1);
    REQUIRE(section.changed());
}

TEST_CASE("a session's label names it", "[admin][section][sessions]")
{
    AdminRig f;
    auto &section = *f.admin.sessions()->sessionSection();
    QSignalSpy label{&section, &AdminSection::labelChanged};
    section.setSessionId(QStringLiteral("single"));
    REQUIRE(section.label() == QStringLiteral("Session „Einzelfoto“"));
    REQUIRE(label.count() == 1);
}

TEST_CASE("a list discard brings back the files' row problems", "[admin][section][sessions]")
{
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(root / "box.json", R"({"current_event": "fest"})");
        Pbox::Testing::writeText(
            root / "events" / "fest" / "event.json",
            R"({"name": "Fest", "sessions": [{"id": "a", "name": "A"}, {"id": "b", "name": "B", "max_copies": 99}]})");
    }};
    const auto field = QStringLiteral("sessions[1].max_copies");
    REQUIRE(namesField(f.admin.problems(), field));
    // An event file with mistakes runs on defaults, so there is one row and nothing to move. A row added by hand
    // shifts the rows too.
    REQUIRE(f.admin.eventBroken());
    auto &sessions = *f.admin.sessions();
    sessions.add();
    REQUIRE_FALSE(namesField(f.admin.problems(), field));
    sessions.listSection()->discard();
    REQUIRE(sessions.rowCount() == 1);
    REQUIRE(namesField(f.admin.problems(), field));
}

TEST_CASE("a session save's row problem goes when the rows shift", "[admin][section][sessions]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QString{}, AdminSessionModel::NameRole));
    auto &section = *sessions.sessionSection();
    section.setSessionId(QStringLiteral("single"));
    section.apply();
    f.settle();
    REQUIRE(namesField(section.problems(), QStringLiteral("sessions[0].name")));
    sessions.add();
    REQUIRE(section.problems().isEmpty());
}
