// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QThread>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <regex>
#include <Pbox/Logging/LogBuffer.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <Pbox/Ui/GuestViewModel.hpp>
#include <Pbox/Ui/PreviewImageProvider.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"
#include "FakeDevices.hpp"

using namespace std::chrono_literals;
namespace fs = std::filesystem;
using Pbox::Testing::ControllerRig;
using Pbox::Ui::AdminSessionModel;
using Pbox::Ui::AdminViewModel;

using Pbox::Testing::AdminRig;
using Pbox::Testing::withPin;
using Pbox::Testing::writeText;

TEST_CASE("the right PIN opens the admin", "[admin]")
{
    AdminRig f{withPin};
    REQUIRE(f.admin.pinSet());
    REQUIRE_FALSE(f.admin.unlock(QStringLiteral("1111")));
    REQUIRE_FALSE(f.admin.unlocked());
    QSignalSpy unlocked{&f.admin, &AdminViewModel::unlockedChanged};
    REQUIRE(f.admin.unlock(QStringLiteral("2468")));
    REQUIRE(f.admin.unlocked());
    REQUIRE(unlocked.count() == 1);
}

TEST_CASE("five wrong PINs lock the pad", "[admin]")
{
    AdminRig f{withPin};
    for (int attempt = 0; attempt < 5; ++attempt)
    {
        REQUIRE_FALSE(f.admin.unlock(QStringLiteral("0000")));
    }
    REQUIRE(f.admin.lockedSeconds() == 30);
    // Even the right PIN does nothing while the pad is locked.
    REQUIRE_FALSE(f.admin.unlock(QStringLiteral("2468")));
    f.now += 29s;
    REQUIRE(f.admin.lockedSeconds() == 1);
    REQUIRE_FALSE(f.admin.unlock(QStringLiteral("2468")));
    f.now += 1s;
    REQUIRE(f.admin.lockedSeconds() == 0);
    REQUIRE(f.admin.unlock(QStringLiteral("2468")));
}

TEST_CASE("no PIN opens at once", "[admin]")
{
    AdminRig f;
    REQUIRE_FALSE(f.admin.pinSet());
    REQUIRE(f.admin.unlock(QString{}));
}

TEST_CASE("an edited event is applied", "[admin]")
{
    AdminRig f;
    f.admin.setCountdown(5);
    f.admin.apply();
    REQUIRE(f.admin.busy());
    f.settle();
    REQUIRE_FALSE(f.admin.busy());
    REQUIRE(f.admin.problems().isEmpty());
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE(f.admin.countdown() == 5);
}

TEST_CASE("problems come back to their fields", "[admin]")
{
    AdminRig f;
    REQUIRE(f.admin.sessions()->setData(f.admin.sessions()->index(0), QString{}, AdminSessionModel::NameRole));
    f.admin.apply();
    f.settle();
    REQUIRE(f.admin.problemFor(QStringLiteral("sessions[0].name")) == QStringLiteral("must not be empty"));
    REQUIRE(f.rig.controller.snapshot().event.sessions.front().name == "Einzelfoto");
    // The edit stays, so the admin can fix it.
    REQUIRE(f.admin.sessions()->data(f.admin.sessions()->index(0), AdminSessionModel::NameRole).toString().isEmpty());
}

TEST_CASE("discard brings back the saved values", "[admin]")
{
    AdminRig f;
    f.admin.setCountdown(9);
    f.admin.setEventName(QStringLiteral("Anders"));
    f.admin.sessions()->add();
    f.admin.setEventDate(QStringLiteral("2026-13-01"));
    REQUIRE_FALSE(f.admin.problems().isEmpty());
    f.admin.discard();
    REQUIRE(f.admin.countdown() == 3);
    REQUIRE(f.admin.eventName() == QStringLiteral("Mein Event"));
    REQUIRE(f.admin.sessions()->rowCount() == 1);
    REQUIRE(f.admin.problems().isEmpty());
}

TEST_CASE("every problem comes back to its field", "[admin]")
{
    AdminRig f;
    f.admin.setCountdown(99);
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QString{}, AdminSessionModel::NameRole));
    const auto saved = f.rig.controller.snapshot().event.sessions;
    f.admin.apply();
    f.settle();
    // Each field shows its own problem, and nothing was saved.
    REQUIRE(f.admin.problemFor(QStringLiteral("countdown")) == QStringLiteral("must be at most 60 seconds"));
    REQUIRE(f.admin.problemFor(QStringLiteral("sessions[0].name")) == QStringLiteral("must not be empty"));
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    REQUIRE(f.rig.controller.snapshot().event.sessions == saved);
}

TEST_CASE("a date that does not parse is never applied", "[admin]")
{
    AdminRig f;
    f.admin.setEventDate(QStringLiteral("2026-11-14"));
    f.admin.setEventDate(QStringLiteral("2026-13-01"));
    REQUIRE(f.admin.problemFor(QStringLiteral("date")) == QStringLiteral("must be a date like 2026-11-14"));
    f.admin.apply();
    f.settle();
    REQUIRE_FALSE(f.rig.controller.snapshot().event.date.has_value());
    // A good date clears the problem again.
    f.admin.setEventDate(QStringLiteral("2026-11-14"));
    REQUIRE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
}

TEST_CASE("a new PIN keeps the event's unsaved edits", "[admin]")
{
    AdminRig f;
    f.admin.setCountdown(7);
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE(f.admin.pinSet());
    REQUIRE(f.admin.countdown() == 7);
}

TEST_CASE("a second change is refused while the first waits", "[admin]")
{
    AdminRig f;
    f.startGuestSession();
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{}, false);
    f.settle();
    REQUIRE(f.admin.busy());
    f.admin.apply();
    f.settle();
    // The first change is still running, and the admin says so.
    REQUIRE(f.admin.busy());
    REQUIRE(f.admin.problems().size() == 1);
    REQUIRE(f.admin.problems().front().toMap().value(QStringLiteral("message")).toString() ==
            QStringLiteral("another change is still being applied, try again once it is done"));
}

TEST_CASE("a new event clears a date that does not parse", "[admin]")
{
    AdminRig f;
    f.admin.setEventDate(QStringLiteral("2026-13-01"));
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{}, false);
    f.settle();
    REQUIRE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
    // The new event's own values can be applied right away.
    f.admin.setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
}

TEST_CASE("a half typed date stays while another field changes", "[admin]")
{
    AdminRig f;
    f.admin.setEventDate(QStringLiteral("2026-1"));
    f.admin.setCountdown(5);
    REQUIRE(f.admin.eventDate() == QStringLiteral("2026-1"));
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
}

TEST_CASE("a date in another form is not taken", "[admin]")
{
    AdminRig f;
    // Qt alone would read these as 2026-11-14 and the field would rewrite what is being typed.
    for (const auto *typed : {"2026/11/14", "2026-11-14x", "2026-11-14 "})
    {
        f.admin.setEventDate(QString::fromLatin1(typed));
        REQUIRE(f.admin.eventDate() == QString::fromLatin1(typed));
        REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
    }
    f.admin.setEventDate(QStringLiteral("2026-11-14"));
    REQUIRE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
}

TEST_CASE("a new event takes its date only in the form shown", "[admin]")
{
    AdminRig f;
    f.admin.createEvent(QStringLiteral("Hochzeit"), QStringLiteral("2026/11/14"), false);
    f.settle();
    REQUIRE(f.admin.currentEvent() != QStringLiteral("hochzeit"));
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
}

TEST_CASE("typing a date says it does not parse only once", "[admin]")
{
    AdminRig f;
    QSignalSpy changed{&f.admin, &AdminViewModel::problemsChanged};
    f.admin.setEventDate(QStringLiteral("2026-1"));
    f.admin.setEventDate(QStringLiteral("2026-11"));
    f.admin.setEventDate(QStringLiteral("2026-11-1"));
    REQUIRE(changed.count() == 1);
}

TEST_CASE("each field's problem can be looked up by its name", "[admin]")
{
    AdminRig f;
    f.admin.setCountdown(99);
    f.admin.apply();
    f.settle();
    const auto by_field = f.admin.fieldProblems();
    REQUIRE(by_field.value(QStringLiteral("countdown")).toString() == QStringLiteral("must be at most 60 seconds"));
    REQUIRE_FALSE(by_field.contains(QString{}));
}

TEST_CASE("a row's problem is found by its row and the date comes first", "[admin]")
{
    AdminRig f;
    REQUIRE(f.admin.sessions()->setData(f.admin.sessions()->index(0), QString{}, AdminSessionModel::NameRole));
    f.admin.apply();
    f.settle();
    REQUIRE(f.admin.fieldProblems().value(QStringLiteral("sessions[0].name")).toString() ==
            QStringLiteral("must not be empty"));
    f.admin.setEventDate(QStringLiteral("2026-1"));
    REQUIRE(f.admin.problems().front().toMap().value(QStringLiteral("field")).toString() == QStringLiteral("date"));
}

TEST_CASE("a refused change keeps the problems already shown", "[admin]")
{
    AdminRig f;
    f.admin.setCountdown(99);
    f.admin.apply();
    f.settle();
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("countdown")).isEmpty());
    f.startGuestSession();
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{}, false);
    f.settle();
    f.admin.apply();
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("countdown")).isEmpty());
    REQUIRE(f.admin.problems().size() == 2);
}

TEST_CASE("a new PIN brings back no row problem a move dropped", "[admin]")
{
    AdminRig f{[](const fs::path &root) {
        writeText(root / "box.json", R"({"current_event": "fest"})");
        writeText(root / "events" / "fest" / "event.json",
                  R"({"name": "Fest", "sessions": [{"id": "a", "name": "A"}, {"id": "a", "name": "B"}]})");
    }};
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("sessions[1].id")).isEmpty());
    f.admin.sessions()->add();
    REQUIRE(f.admin.problemFor(QStringLiteral("sessions[1].id")).isEmpty());
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE(f.admin.pinSet());
    REQUIRE(f.admin.problemFor(QStringLiteral("sessions[1].id")).isEmpty());
}

TEST_CASE("an open menu holds new sessions back", "[admin]")
{
    // Declared first, so it outlives the box that reports into it.
    std::optional<Pbox::GuestState> last;
    AdminRig f;
    f.rig.controller.photobox().addObserver([&last](const Pbox::GuestState &state) { last = state; });
    REQUIRE(f.admin.unlocked());
    f.rig.controller.photobox().startSession("single");
    f.settle();
    REQUIRE(last.has_value());
    REQUIRE(last->held);
    REQUIRE_FALSE(last->active_session.has_value());
    f.admin.lock();
    f.rig.controller.photobox().startSession("single");
    f.settle();
    REQUIRE(last->active_session == "single");
}

TEST_CASE("a locked menu changes nothing", "[admin]")
{
    AdminRig f;
    f.admin.lock();
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE_FALSE(f.admin.busy());
    REQUIRE_FALSE(f.admin.pinSet());
}

TEST_CASE("a box file with mistakes still asks for its PIN", "[admin]")
{
    AdminRig f{[](const fs::path &root) {
        writeText(root / "box.json", R"({"admin_pin": "2468", "phone_download": {"address": "ftp://x"}})");
    }};
    REQUIRE(f.admin.boxBroken());
    REQUIRE(f.admin.pinSet());
    REQUIRE_FALSE(f.admin.unlock(QString{}));
    REQUIRE(f.admin.unlock(QStringLiteral("2468")));
}

TEST_CASE("a box file that cannot be read lets no PIN in", "[admin]")
{
    AdminRig f{[](const fs::path &root) { writeText(root / "box.json", R"({"admin_pin": "2468",)"); }};
    REQUIRE(f.admin.repairNeeded());
    REQUIRE_FALSE(f.admin.unlock(QString{}));
    REQUIRE_FALSE(f.admin.unlock(QStringLiteral("2468")));
    REQUIRE_FALSE(f.admin.unlocked());
}

TEST_CASE("a broken event file is replaced only on purpose", "[admin]")
{
    AdminRig f{[](const fs::path &root) {
        writeText(root / "box.json", R"({"current_event": "mein-event"})");
        writeText(root / "events" / "mein-event" / "event.json", R"({"name": "Fest", "countdown": "x"})");
    }};
    REQUIRE(f.admin.eventBroken());
    f.admin.setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    REQUIRE(f.admin.eventBroken());
    f.admin.setCountdown(5);
    f.admin.apply(true);
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE_FALSE(f.admin.eventBroken());
}

TEST_CASE("replacing a broken event without edits takes the banner away", "[admin]")
{
    AdminRig f{[](const fs::path &root) {
        writeText(root / "box.json", R"({"current_event": "mein-event"})");
        writeText(root / "events" / "mein-event" / "event.json", R"({"countdown": "x"})");
    }};
    REQUIRE(f.admin.eventBroken());
    f.admin.apply(true);
    f.settle();
    REQUIRE_FALSE(f.admin.eventBroken());
}

TEST_CASE("a picked template is copied into the event", "[admin][files]")
{
    AdminRig f;
    const auto source = f.rig.dir.path() / "stick" / "rahmen.svg";
    writeText(source, "<svg/>");
    QSignalSpy imported{&f.admin, &AdminViewModel::imported};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString(source.string())), 0);
    f.settle();
    REQUIRE(imported.count() == 1);
    REQUIRE(imported.front().at(0).toString() == QStringLiteral("templates/rahmen.svg"));
    REQUIRE(imported.front().at(1).toInt() == 0);
    const auto event_folder = f.rig.dir.path() / "events" / f.rig.controller.snapshot().event_id;
    REQUIRE(fs::exists(event_folder / "templates" / "rahmen.svg"));
}

TEST_CASE("a picked certificate goes to the box, not the event", "[admin][files]")
{
    AdminRig f;
    const auto source = f.rig.dir.path() / "stick" / "nas.pem";
    writeText(source, "-----BEGIN CERTIFICATE-----");
    QSignalSpy imported{&f.admin, &AdminViewModel::imported};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString(source.string())), 1);
    f.settle();
    REQUIRE(imported.count() == 1);
    REQUIRE(imported.front().at(0).toString() == QStringLiteral("certificates/nas.pem"));
    REQUIRE(fs::exists(f.rig.dir.path() / "certificates" / "nas.pem"));
}

TEST_CASE("a picked file that is gone says so", "[admin][files]")
{
    AdminRig f;
    QSignalSpy failed{&f.admin, &AdminViewModel::importFailed};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString((f.rig.dir.path() / "gone.svg").string())), 0);
    f.settle();
    REQUIRE(failed.count() == 1);
}

TEST_CASE("a file with no place is refused", "[admin][files]")
{
    AdminRig f;
    const auto source = f.rig.dir.path() / "stick" / "rahmen.svg";
    writeText(source, "<svg/>");
    QSignalSpy failed{&f.admin, &AdminViewModel::importFailed};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString(source.string())), 7);
    f.settle();
    REQUIRE(failed.count() == 1);
}

TEST_CASE("a locked menu copies nothing", "[admin][files]")
{
    AdminRig f;
    const auto source = f.rig.dir.path() / "stick" / "rahmen.svg";
    writeText(source, "<svg/>");
    f.admin.lock();
    QSignalSpy imported{&f.admin, &AdminViewModel::imported};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString(source.string())), 0);
    f.settle();
    REQUIRE(imported.count() == 0);
}

TEST_CASE("a broken file stays shown after a change and a discard", "[admin]")
{
    AdminRig f{
        [](const fs::path &root) { writeText(root / "box.json", R"({"phone_download": {"address": "ftp://x"}})"); }};
    const auto names_the_file = [&f] {
        const auto problems = f.admin.problems();
        return std::ranges::any_of(problems, [](const QVariant &problem) {
            return problem.toMap().value(QStringLiteral("file")).toString() == QStringLiteral("box.json");
        });
    };
    REQUIRE(names_the_file());
    f.admin.setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE(names_the_file());
    f.admin.discard();
    REQUIRE(names_the_file());
}

TEST_CASE("the menu locks after a while without a touch", "[admin]")
{
    AdminRig f{{}, 50ms};
    REQUIRE(f.admin.unlock(QString{}));
    QElapsedTimer waited;
    waited.start();
    while (f.admin.unlocked() and waited.elapsed() < 2000)
    {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
    REQUIRE_FALSE(f.admin.unlocked());
}

TEST_CASE("the PIN never reaches the log", "[admin]")
{
    Pbox::setupLogging();
    AdminRig f{withPin};
    REQUIRE_FALSE(f.admin.unlock(QStringLiteral("1111")));
    REQUIRE(f.admin.unlock(QStringLiteral("2468")));
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    Pbox::createLogger("admin-test")->flush_log();
    // Only the PINs on their own count, because a timestamp or a thread id may hold the same digits.
    const std::regex pin{R"((^|\D)(2468|1357|1111)(\D|$))"};
    for (const auto &line : Pbox::recentLogLines())
    {
        REQUIRE_FALSE(std::regex_search(line, pin));
    }
}

TEST_CASE("sessions can be added, moved and removed", "[admin]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    sessions.add();
    sessions.add();
    REQUIRE(sessions.rowCount() == 3);
    REQUIRE(sessions.data(sessions.index(1), AdminSessionModel::SessionIdRole).toString() ==
            QStringLiteral("session-1"));
    REQUIRE(sessions.data(sessions.index(2), AdminSessionModel::SessionIdRole).toString() ==
            QStringLiteral("session-2"));
    sessions.move(2, 0);
    sessions.remove(1);
    f.admin.apply();
    f.settle();
    REQUIRE(f.admin.problems().isEmpty());
    const auto saved = f.rig.controller.snapshot().event.sessions;
    REQUIRE(saved.size() == 2);
    REQUIRE(saved[0].id == "session-2");
    REQUIRE(saved[1].id == "session-1");
}

TEST_CASE("a session refuses a colour or a print mode it cannot save", "[admin]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    const auto first = sessions.index(0);
    REQUIRE_FALSE(sessions.setData(first, QStringLiteral("nonsense"), AdminSessionModel::ColorRole));
    REQUIRE_FALSE(sessions.setData(first, 3, AdminSessionModel::PrintModeRole));
    REQUIRE(sessions.setData(first, QStringLiteral("#1565c0"), AdminSessionModel::ColorRole));
    REQUIRE_FALSE(sessions.setData(sessions.index(5), QStringLiteral("Weg"), AdminSessionModel::NameRole));
    REQUIRE(sessions.flags(sessions.index(5)) == Qt::NoItemFlags);
}

TEST_CASE("the status follows the devices", "[admin]")
{
    AdminRig f;
    const auto &status = *f.admin.status();
    REQUIRE(status.rowCount() == 2);
    f.rig.fakes.built.front().printer->setHealth(Pbox::DeviceHealth::Error);
    f.settle();
    REQUIRE(status.data(status.index(1), Pbox::Ui::DeviceStatusModel::HealthRole).toInt() == 2);
}

TEST_CASE("a new PIN takes effect at once", "[admin]")
{
    AdminRig f;
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE(f.admin.pinSet());
    f.admin.lock();
    REQUIRE_FALSE(f.admin.unlock(QString{}));
    REQUIRE(f.admin.unlock(QStringLiteral("1357")));
}

TEST_CASE("the guest view model shows the pause", "[admin]")
{
    AdminRig f;
    Pbox::Ui::PreviewImageProvider previews;
    Pbox::Ui::GuestViewModel guest{f.rig.controller.photobox(), previews};
    f.settle();
    f.startGuestSession();
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{}, false);
    f.settle();
    REQUIRE(guest.paused());
    REQUIRE(f.admin.waitingForGuests());
}

TEST_CASE("one picked file is copied at a time", "[admin][import]")
{
    AdminRig f;
    const auto first = f.rig.dir.path() / "first.pem";
    const auto second = f.rig.dir.path() / "second.pem";
    Pbox::Testing::writeText(first, "a");
    Pbox::Testing::writeText(second, "b");
    QSignalSpy imported{&f.admin, &AdminViewModel::imported};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString(first.string())), 1);
    REQUIRE(f.admin.importing());
    // Its answer would not say whose file it was, so the second waits for nobody.
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString(second.string())), 1);
    f.settle();
    REQUIRE_FALSE(f.admin.importing());
    REQUIRE(imported.count() == 1);
    REQUIRE(imported.front().front().toString() == QStringLiteral("certificates/first.pem"));
}

TEST_CASE("a copy that fails ends too", "[admin][import]")
{
    AdminRig f;
    QSignalSpy failed{&f.admin, &AdminViewModel::importFailed};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString((f.rig.dir.path() / "gone.pem").string())), 1);
    REQUIRE(f.admin.importing());
    f.settle();
    REQUIRE_FALSE(f.admin.importing());
    REQUIRE(failed.count() == 1);
}

TEST_CASE("a locked menu answers a pick with a failure", "[admin][import]")
{
    AdminRig f;
    f.admin.lock();
    QSignalSpy failed{&f.admin, &AdminViewModel::importFailed};
    f.admin.importFile(QUrl::fromLocalFile(QStringLiteral("/nowhere.pem")), 1);
    REQUIRE(failed.count() == 1);
    REQUIRE_FALSE(f.admin.importing());
}
