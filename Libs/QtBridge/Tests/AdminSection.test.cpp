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
    f.admin.setPin(QStringLiteral("12"), false);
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
    f.admin.setPin(QStringLiteral("12"), false);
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
    f.admin.apply();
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
