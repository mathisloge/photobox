// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QSignalSpy>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <Pbox/Ui/AdminSection.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"

using namespace std::chrono_literals;
using Pbox::Testing::AdminRig;
using Pbox::Ui::AdminSection;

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
