// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <Pbox/Ui/AdminBoxModel.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"

using namespace std::chrono_literals;
using Pbox::Testing::AdminRig;

TEST_CASE("Wi-Fi edits apply with the next Apply", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    box.setWifiPassword(QStringLiteral("geheim12"));
    f.admin.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().box;
    REQUIRE(saved.wifi.has_value());
    REQUIRE(saved.wifi->ssid == "Photobox");
    REQUIRE(saved.wifi->password == "geheim12");
    // The devices were built again, because the Wi-Fi join code is theirs.
    REQUIRE(f.rig.fakes.built.size() == 2);
}

TEST_CASE("an event change alone rebuilds no device", "[admin][box]")
{
    AdminRig f;
    f.admin.eventFields()->setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE(f.rig.fakes.built.size() == 1);
}

TEST_CASE("a box change that is refused leaves the event unsaved", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setDownloadEnabled(true);
    box.setDownloadPort(80);
    box.setDownloadAddress(QStringLiteral("ftp://x"));
    f.admin.eventFields()->setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("phone_download.address")).isEmpty());
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    // Both drafts stay, so the admin can fix the address and apply again.
    REQUIRE(f.admin.eventFields()->countdown() == 5);
    REQUIRE(box.downloadAddress() == QStringLiteral("ftp://x"));
}

TEST_CASE("a saved box keeps the event's edits when the event is refused", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.eventFields()->setCountdown(99);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().box.wifi.has_value());
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    // The event's draft stays for fixing, next to its problem.
    REQUIRE(f.admin.eventFields()->countdown() == 99);
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("countdown")).isEmpty());
    REQUIRE_FALSE(box.changed(f.rig.controller.snapshot().box));
}

TEST_CASE("a box change and an event change apply together", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.eventFields()->setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().box.wifi.has_value());
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE_FALSE(f.admin.busy());
}

TEST_CASE("a new PIN keeps unsaved Wi-Fi edits", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE(f.admin.pinSet());
    REQUIRE(box.wifiSsid() == QStringLiteral("Photobox"));
    // The PIN went alone, so the Wi-Fi is still only a draft.
    REQUIRE_FALSE(f.rig.controller.snapshot().box.wifi.has_value());
}

TEST_CASE("the PIN alone is no box change", "[admin][box]")
{
    AdminRig f;
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE_FALSE(f.admin.box()->changed(f.rig.controller.snapshot().box));
}

TEST_CASE("discard resets the box draft", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.discard();
    REQUIRE_FALSE(box.wifiEnabled());
    REQUIRE(box.wifiSsid().isEmpty());
}

TEST_CASE("a switched off block keeps its fields", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    box.setWifiEnabled(false);
    REQUIRE_FALSE(box.draft().wifi.has_value());
    box.setWifiEnabled(true);
    REQUIRE(box.draft().wifi->ssid == "Photobox");
}

TEST_CASE("an address from the list becomes the download address", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setDownloadEnabled(true);
    box.useAddress(QStringLiteral("192.168.4.1"));
    REQUIRE(box.downloadAddress() == QStringLiteral("http://192.168.4.1:8080"));
}

namespace
{
const Pbox::PaperSize kPostcard{.media = "jpn_hagaki_100x148mm",
                                .label = "100 × 148 mm, randlos",
                                .borderless = true,
                                .options = {{"media-col", "{media-size={x-dimension=10000 y-dimension=14800}}"}}};
} // namespace

TEST_CASE("the printers come from the box", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.queues = {{.name = "selphy", .description = "Canon SELPHY CP1500", .is_default = true}};
    auto &box = *f.admin.box();
    box.refreshPrinters();
    f.settle();
    REQUIRE(box.printerQueues().size() == 1);
    const auto queue = box.printerQueues().front().toMap();
    REQUIRE(queue.value(QStringLiteral("name")).toString() == QStringLiteral("selphy"));
    REQUIRE(queue.value(QStringLiteral("description")).toString() == QStringLiteral("Canon SELPHY CP1500"));
    REQUIRE(queue.value(QStringLiteral("isDefault")).toBool());
}

TEST_CASE("choosing a paper writes its options", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.paper["selphy"] = {kPostcard};
    auto &box = *f.admin.box();
    box.setPrinterEnabled(true);
    box.setPrinterDestination(QStringLiteral("selphy"));
    f.settle();
    // The first entry leaves the size to the printer, then the printer's own sizes follow.
    REQUIRE(box.paperSizes().size() == 2);
    REQUIRE(box.paperSizes().at(1).toMap().value(QStringLiteral("borderless")).toBool());
    box.choosePaper(QStringLiteral("jpn_hagaki_100x148mm"));
    REQUIRE(box.paperSize() == QStringLiteral("jpn_hagaki_100x148mm"));
    f.admin.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().box.printer;
    REQUIRE(saved.has_value());
    REQUIRE(saved->destination == "selphy");
    REQUIRE(saved->options == kPostcard.options);
}

TEST_CASE("refreshing keeps a typed destination", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.queues = {{.name = "selphy", .description = "Canon SELPHY CP1500", .is_default = true}};
    auto &box = *f.admin.box();
    box.setPrinterEnabled(true);
    box.setPrinterDestination(QStringLiteral("ipp://drucker.local/ipp/print"));
    box.refreshPrinters();
    f.settle();
    REQUIRE(box.printerDestination() == QStringLiteral("ipp://drucker.local/ipp/print"));
}

TEST_CASE("a printer that cannot be reached says why", "[admin][box][printer]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setPrinterEnabled(true);
    box.setPrinterDestination(QStringLiteral("nope"));
    f.settle();
    REQUIRE(box.paperSizes().isEmpty());
    REQUIRE(box.printerProblem().contains(QStringLiteral("cannot be reached")));
}

TEST_CASE("paper sizes of a printer no longer chosen are dropped", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.paper["selphy"] = {kPostcard};
    f.rig.fakes.paper["zebra"] = {};
    auto &box = *f.admin.box();
    box.setPrinterEnabled(true);
    box.setPrinterDestination(QStringLiteral("selphy"));
    // Changed before the first answer came, so that answer belongs to another printer.
    box.setPrinterDestination(QStringLiteral("zebra"));
    f.settle();
    REQUIRE(box.paperSizes().isEmpty());
}

TEST_CASE("a new printer shows none of the old printer's sizes", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.paper["selphy"] = {kPostcard};
    auto &box = *f.admin.box();
    box.setPrinterEnabled(true);
    box.setPrinterDestination(QStringLiteral("selphy"));
    f.settle();
    REQUIRE_FALSE(box.paperSizes().isEmpty());
    // Until the new printer answers, no size of the old one can be picked for it.
    box.setPrinterDestination(QStringLiteral("zebra"));
    REQUIRE(box.paperSizes().isEmpty());
    box.choosePaper(QStringLiteral("jpn_hagaki_100x148mm"));
    REQUIRE(box.paperSize().isEmpty());
    REQUIRE(box.draft().printer->options.empty());
}

TEST_CASE("a printer list that fails says so", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.printers_fail = true;
    auto &box = *f.admin.box();
    box.refreshPrinters();
    f.settle();
    REQUIRE(box.printerQueues().isEmpty());
    REQUIRE_FALSE(box.printerProblem().isEmpty());
}

TEST_CASE("a printer list still queued at shutdown lets the model go", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.queues = {{.name = "selphy", .description = "Canon SELPHY CP1500", .is_default = true}};
    auto &box = *f.admin.box();
    box.refreshPrinters();
    // Not settled, so the listing is still queued when the box shuts down.
    f.rig.shutDown();
    QCoreApplication::processEvents();
    REQUIRE(box.printerProblem().isEmpty());
    REQUIRE(box.printerQueues().isEmpty());
    // The rig's destructor checks the rest: the model's wait for this list must not hang.
}

TEST_CASE("a chosen paper size can be taken back", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.paper["selphy"] = {kPostcard};
    auto &box = *f.admin.box();
    box.setPrinterEnabled(true);
    box.setPrinterDestination(QStringLiteral("selphy"));
    f.settle();
    box.choosePaper(QStringLiteral("jpn_hagaki_100x148mm"));
    REQUIRE_FALSE(box.draft().printer->options.empty());
    box.choosePaper(QString{});
    REQUIRE(box.paperSize().isEmpty());
    REQUIRE(box.draft().printer->options.empty());
}

TEST_CASE("a discard reads the saved printer's sizes again", "[admin][box][printer]")
{
    AdminRig f;
    f.rig.fakes.paper["selphy"] = {kPostcard};
    f.rig.fakes.paper["zebra"] = {};
    auto &box = *f.admin.box();
    box.setPrinterEnabled(true);
    box.setPrinterDestination(QStringLiteral("selphy"));
    f.admin.apply();
    f.settle();
    box.refreshPrinters();
    box.setPrinterDestination(QStringLiteral("zebra"));
    f.settle();
    f.admin.discard();
    f.settle();
    REQUIRE(box.printerDestination() == QStringLiteral("selphy"));
    REQUIRE(box.paperSizes().size() == 2);
}

TEST_CASE("a saved box with an old problem in the event still applies the new event", "[admin][box]")
{
    AdminRig f;
    // The saved event names a template that cannot be read, which every save of the box reports again.
    auto &sessions = *f.admin.sessions();
    using Role = Pbox::Ui::AdminSessionModel::Role;
    REQUIRE(sessions.setData(sessions.index(0), QStringLiteral("templates/gone.svg"), Role::TemplateRole));
    REQUIRE(sessions.setData(sessions.index(0), QStringList{QStringLiteral("a")}, Role::SlotsRole));
    f.admin.apply();
    f.settle();
    REQUIRE_FALSE(f.admin.problems().isEmpty());
    REQUIRE(f.rig.controller.snapshot().event.sessions.front().collage.has_value());
    REQUIRE(sessions.setData(sessions.index(0), QString{}, Role::TemplateRole));
    f.admin.box()->setWifiEnabled(true);
    f.admin.box()->setWifiSsid(QStringLiteral("Photobox"));
    f.admin.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.wifi.has_value());
    REQUIRE_FALSE(saved.event.sessions.front().collage.has_value());
    REQUIRE(f.admin.problems().isEmpty());
}

TEST_CASE("another event keeps what was typed for the box", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{}, false);
    f.settle();
    const auto moved = f.rig.controller.snapshot();
    REQUIRE_FALSE(moved.box.wifi.has_value());
    REQUIRE(box.wifiEnabled());
    REQUIRE(box.wifiSsid() == QStringLiteral("Photobox"));
    // Applying now saves it, and the box stays on the new event.
    f.admin.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE(saved.box.wifi.has_value());
    REQUIRE(saved.event_id == moved.event_id);
    REQUIRE(saved.box.current_event == moved.box.current_event);
}

TEST_CASE("another event with no box edit rebuilds nothing more", "[admin][box]")
{
    AdminRig f;
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{}, false);
    f.settle();
    const auto built = f.rig.fakes.built.size();
    REQUIRE_FALSE(f.admin.box()->changed(f.rig.controller.snapshot().box));
    f.admin.eventFields()->setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.fakes.built.size() == built);
}

TEST_CASE("a broken box.json goes with the tick, even without an edit", "[admin][box]")
{
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(root / "box.json",
                                 R"({"admin_pin": "2468", "phone_download": {"address": "ftp://x"}})");
    }};
    REQUIRE(f.admin.unlock(QStringLiteral("2468")));
    REQUIRE(f.admin.boxBroken());
    f.admin.apply(false);
    f.settle();
    REQUIRE(f.admin.boxBroken());
    f.admin.apply(true);
    f.settle();
    REQUIRE_FALSE(f.admin.boxBroken());
    // The menu must still open with the PIN it had.
    REQUIRE(f.rig.controller.snapshot().box.admin_pin == "2468");
}

TEST_CASE("the download address follows its port", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setDownloadPort(8080);
    box.useAddress(QStringLiteral("192.168.4.1"));
    REQUIRE(box.downloadAddress() == QStringLiteral("http://192.168.4.1:8080"));
    box.setDownloadPort(9000);
    REQUIRE(box.downloadAddress() == QStringLiteral("http://192.168.4.1:9000"));
    // One typed by hand may lead through something that forwards, so it stays.
    box.setDownloadAddress(QStringLiteral("http://fotos.local"));
    box.setDownloadPort(9001);
    REQUIRE(box.downloadAddress() == QStringLiteral("http://fotos.local"));
    box.setDownloadAddress(QStringLiteral("http://192.168.4.1:80"));
    box.setDownloadPort(9002);
    REQUIRE(box.downloadAddress() == QStringLiteral("http://192.168.4.1:80"));
}

TEST_CASE("a box that could not be saved stops the event too", "[admin][box]")
{
    AdminRig f;
    // The folder stays, so the event's file cannot be made anew, which the box needs before it can name it.
    std::filesystem::remove(f.rig.dir.path() / "events" / f.rig.controller.snapshot().event_id / "event.json");
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.eventFields()->setCountdown(5);
    f.admin.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot();
    REQUIRE_FALSE(saved.box.wifi.has_value());
    REQUIRE(saved.event.countdown == std::chrono::seconds{3});
    // Both drafts stay and the admin is told.
    REQUIRE_FALSE(f.admin.problems().isEmpty());
    REQUIRE(box.wifiSsid() == QStringLiteral("Photobox"));
    REQUIRE(f.admin.eventFields()->countdown() == 5);
}

TEST_CASE("the tick replaces a broken event together with a box edit", "[admin][box]")
{
    AdminRig f{[](const std::filesystem::path &root) {
        Pbox::Testing::writeText(root / "box.json", R"({"current_event": "fest"})");
        Pbox::Testing::writeText(root / "events" / "fest" / "event.json", "{");
    }};
    REQUIRE(f.admin.eventBroken());
    f.admin.box()->setWifiEnabled(true);
    f.admin.box()->setWifiSsid(QStringLiteral("Photobox"));
    f.admin.apply(true);
    f.settle();
    REQUIRE_FALSE(f.admin.eventBroken());
    REQUIRE(f.rig.controller.snapshot().box.wifi.has_value());
}

TEST_CASE("keeping photos on the camera is a box edit", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    const auto saved = f.rig.controller.snapshot().box;
    REQUIRE_FALSE(box.keepPhotosOnCamera());
    box.setKeepPhotosOnCamera(true);
    REQUIRE(box.draft().keep_photos_on_camera);
    REQUIRE(box.changed(saved));
    REQUIRE(box.boxSection()->changed());
    box.boxSection()->discard();
    REQUIRE_FALSE(box.keepPhotosOnCamera());
    REQUIRE_FALSE(box.changed(saved));
}
