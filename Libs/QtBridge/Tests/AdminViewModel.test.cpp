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

namespace
{
// The page of the rig's one session, as the Sessions page opens it.
Pbox::Ui::AdminSection &openSession(AdminRig &f)
{
    auto &section = *f.admin.sessions()->sessionSection();
    section.setSessionId(QStringLiteral("single"));
    f.admin.setOpenSection(&section);
    return section;
}
} // namespace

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
    f.admin.eventFields()->setName(QStringLiteral("Anders"));
    f.admin.eventFields()->detailsSection()->apply();
    REQUIRE(f.admin.busy());
    f.settle();
    REQUIRE_FALSE(f.admin.busy());
    REQUIRE(f.admin.problems().isEmpty());
    REQUIRE(f.rig.controller.snapshot().event.name == "Anders");
    REQUIRE(f.admin.eventFields()->name() == QStringLiteral("Anders"));
}

TEST_CASE("problems come back to their fields", "[admin]")
{
    AdminRig f;
    REQUIRE(f.admin.sessions()->setData(f.admin.sessions()->index(0), QString{}, AdminSessionModel::NameRole));
    auto &section = openSession(f);
    section.apply();
    f.settle();
    REQUIRE(section.fieldProblems().value(QStringLiteral("sessions[0].name")) == QStringLiteral("must not be empty"));
    REQUIRE(f.rig.controller.snapshot().event.sessions.front().name == "Einzelfoto");
    // The edit stays, so the admin can fix it.
    REQUIRE(f.admin.sessions()->data(f.admin.sessions()->index(0), AdminSessionModel::NameRole).toString().isEmpty());
}

TEST_CASE("discard brings back the saved values", "[admin]")
{
    AdminRig f;
    f.admin.eventFields()->setCountdown(9);
    f.admin.eventFields()->setName(QStringLiteral("Anders"));
    f.admin.sessions()->add();
    f.admin.eventFields()->setDate(QStringLiteral("2026-13-01"));
    REQUIRE_FALSE(f.admin.problems().isEmpty());
    f.admin.eventFields()->timingSection()->discard();
    f.admin.eventFields()->detailsSection()->discard();
    f.admin.sessions()->listSection()->discard();
    REQUIRE(f.admin.eventFields()->countdown() == 3);
    REQUIRE(f.admin.eventFields()->name() == QStringLiteral("Mein Event"));
    REQUIRE(f.admin.sessions()->rowCount() == 1);
    REQUIRE(f.admin.problems().isEmpty());
}

TEST_CASE("every problem comes back to its field", "[admin]")
{
    AdminRig f;
    f.admin.eventFields()->setCountdown(99);
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QString{}, AdminSessionModel::NameRole));
    const auto saved = f.rig.controller.snapshot().event.sessions;
    auto &timing = *f.admin.eventFields()->timingSection();
    timing.apply();
    f.settle();
    auto &session = openSession(f);
    session.apply();
    f.settle();
    // Each field shows its own problem, and nothing was saved.
    REQUIRE(timing.fieldProblems().value(QStringLiteral("countdown")) == QStringLiteral("must be at most 60 seconds"));
    REQUIRE(session.fieldProblems().value(QStringLiteral("sessions[0].name")) == QStringLiteral("must not be empty"));
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    REQUIRE(f.rig.controller.snapshot().event.sessions == saved);
}

TEST_CASE("a date that does not parse is never applied", "[admin]")
{
    AdminRig f;
    f.admin.eventFields()->setDate(QStringLiteral("2026-11-14"));
    f.admin.eventFields()->setDate(QStringLiteral("2026-13-01"));
    REQUIRE(f.admin.problemFor(QStringLiteral("date")) == QStringLiteral("must be a date like 2026-11-14"));
    f.admin.eventFields()->detailsSection()->apply();
    f.settle();
    REQUIRE_FALSE(f.rig.controller.snapshot().event.date.has_value());
    // A good date clears the problem again.
    f.admin.eventFields()->setDate(QStringLiteral("2026-11-14"));
    REQUIRE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
}

TEST_CASE("a new PIN keeps the event's unsaved edits", "[admin]")
{
    AdminRig f;
    f.admin.eventFields()->setCountdown(7);
    f.admin.setPin(QStringLiteral("1357"));
    f.settle();
    REQUIRE(f.admin.pinSet());
    REQUIRE(f.admin.eventFields()->countdown() == 7);
}

TEST_CASE("another event starts every draft from what is saved", "[admin]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Fest-WLAN"));
    REQUIRE(box.networkSection()->changed());
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.name == "Hochzeit");
    REQUIRE(box.wifiSsid().isEmpty());
    for (auto *section :
         {box.printerSection(), box.storageSection(), box.buzzerSection(), box.networkSection(), box.boxSection()})
    {
        INFO(section->label().toStdString());
        REQUIRE_FALSE(section->changed());
    }
}

TEST_CASE("a second change is refused while the first waits", "[admin]")
{
    AdminRig f;
    f.startGuestSession();
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
    f.settle();
    REQUIRE(f.admin.busy());
    f.admin.eventFields()->setCountdown(5);
    auto &timing = *f.admin.eventFields()->timingSection();
    timing.apply();
    f.settle();
    // The first change is still running, and the admin says so.
    REQUIRE(f.admin.busy());
    REQUIRE(timing.problems().size() == 1);
    REQUIRE(timing.problems().front().toMap().value(QStringLiteral("message")).toString() ==
            QStringLiteral("another change is still being applied, try again once it is done"));
}

TEST_CASE("a new event clears a date that does not parse", "[admin]")
{
    AdminRig f;
    f.admin.eventFields()->setDate(QStringLiteral("2026-13-01"));
    f.admin.createEvent(QStringLiteral("Hochzeit"), QStringLiteral("2026-13-40"));
    REQUIRE_FALSE(f.admin.newEventProblem().isEmpty());
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
    f.settle();
    REQUIRE(f.admin.newEventProblem().isEmpty());
    REQUIRE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
    // The new event's own values can be applied right away.
    f.admin.eventFields()->setCountdown(5);
    f.admin.eventFields()->timingSection()->apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
}

TEST_CASE("a half typed date stays while another field changes", "[admin]")
{
    AdminRig f;
    f.admin.eventFields()->setDate(QStringLiteral("2026-1"));
    f.admin.eventFields()->setCountdown(5);
    REQUIRE(f.admin.eventFields()->date() == QStringLiteral("2026-1"));
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
}

TEST_CASE("a date in another form is not taken", "[admin]")
{
    AdminRig f;
    // Qt alone would read these as 2026-11-14 and the field would rewrite what is being typed.
    for (const auto *typed : {"2026/11/14", "2026-11-14x", "2026-11-14 "})
    {
        f.admin.eventFields()->setDate(QString::fromLatin1(typed));
        REQUIRE(f.admin.eventFields()->date() == QString::fromLatin1(typed));
        REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
    }
    f.admin.eventFields()->setDate(QStringLiteral("2026-11-14"));
    REQUIRE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
}

TEST_CASE("a new event takes its date only in the form shown", "[admin]")
{
    AdminRig f;
    f.admin.createEvent(QStringLiteral("Hochzeit"), QStringLiteral("2026/11/14"));
    f.settle();
    REQUIRE(f.admin.currentEvent() != QStringLiteral("hochzeit"));
    REQUIRE_FALSE(f.admin.newEventProblem().isEmpty());
}

TEST_CASE("a new event's wrong date shows at its own field", "[admin]")
{
    AdminRig f;
    const auto before = f.rig.controller.snapshot();
    QSignalSpy changed{&f.admin, &AdminViewModel::newEventProblemChanged};
    f.admin.createEvent(QStringLiteral("X"), QStringLiteral("2026-13-40"));
    f.settle();
    REQUIRE(f.admin.newEventProblem() == QStringLiteral("must be a date like 2026-11-14"));
    REQUIRE(changed.count() == 1);
    // The running event's date field stays clean.
    REQUIRE(f.admin.problemFor(QStringLiteral("date")).isEmpty());
    for (const auto &problem : f.admin.problems())
    {
        REQUIRE(problem.toMap().value(QStringLiteral("field")).toString() != QStringLiteral("date"));
    }
    const auto after = f.rig.controller.snapshot();
    REQUIRE(after.events.size() == before.events.size());
    REQUIRE(after.event_id == before.event_id);
    // The next person starts without it.
    f.admin.lock();
    REQUIRE(f.admin.newEventProblem().isEmpty());
}

TEST_CASE("another event takes the new event's problem away", "[admin]")
{
    AdminRig f;
    const auto first = f.admin.currentEvent();
    f.admin.createEvent(QStringLiteral("X"), QStringLiteral("2026-13-40"));
    REQUIRE_FALSE(f.admin.newEventProblem().isEmpty());
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
    REQUIRE(f.admin.newEventProblem().isEmpty());
    f.settle();
    f.admin.createEvent(QStringLiteral("X"), QStringLiteral("2026-13-40"));
    REQUIRE_FALSE(f.admin.newEventProblem().isEmpty());
    f.admin.switchEvent(first);
    f.settle();
    REQUIRE(f.admin.currentEvent() == first);
    REQUIRE(f.admin.newEventProblem().isEmpty());
}

TEST_CASE("typing a date says it does not parse only once", "[admin]")
{
    AdminRig f;
    QSignalSpy changed{&f.admin, &AdminViewModel::problemsChanged};
    f.admin.eventFields()->setDate(QStringLiteral("2026-1"));
    f.admin.eventFields()->setDate(QStringLiteral("2026-11"));
    f.admin.eventFields()->setDate(QStringLiteral("2026-11-1"));
    REQUIRE(changed.count() == 1);
}

TEST_CASE("each field's problem can be looked up by its name", "[admin]")
{
    AdminRig f;
    f.admin.eventFields()->setCountdown(99);
    auto &timing = *f.admin.eventFields()->timingSection();
    timing.apply();
    f.settle();
    const auto by_field = timing.fieldProblems();
    REQUIRE(by_field.value(QStringLiteral("countdown")).toString() == QStringLiteral("must be at most 60 seconds"));
    REQUIRE_FALSE(by_field.contains(QString{}));
}

TEST_CASE("a row's problem is found by its row and the date comes first", "[admin]")
{
    AdminRig f;
    REQUIRE(f.admin.sessions()->setData(f.admin.sessions()->index(0), QString{}, AdminSessionModel::NameRole));
    auto &section = openSession(f);
    section.apply();
    f.settle();
    REQUIRE(section.fieldProblems().value(QStringLiteral("sessions[0].name")).toString() ==
            QStringLiteral("must not be empty"));
    f.admin.eventFields()->setDate(QStringLiteral("2026-1"));
    REQUIRE(f.admin.problems().front().toMap().value(QStringLiteral("field")).toString() == QStringLiteral("date"));
}

TEST_CASE("a refused change keeps the problems already shown", "[admin]")
{
    AdminRig f;
    // The session starts first, because the lock for its start takes the last change's problems.
    f.startGuestSession();
    f.admin.eventFields()->setCountdown(99);
    auto &timing = *f.admin.eventFields()->timingSection();
    timing.apply();
    f.settle();
    REQUIRE(timing.fieldProblems().contains(QStringLiteral("countdown")));
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
    f.settle();
    timing.apply();
    REQUIRE(timing.fieldProblems().contains(QStringLiteral("countdown")));
    REQUIRE(timing.problems().size() == 2);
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
    f.admin.setPin(QStringLiteral("1357"));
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
    f.admin.setPin(QStringLiteral("1357"));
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
    f.admin.eventFields()->setCountdown(5);
    auto &timing = *f.admin.eventFields()->timingSection();
    timing.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    REQUIRE(f.admin.eventBroken());
    f.admin.eventFields()->setCountdown(5);
    f.admin.setReplaceBroken(true);
    timing.apply();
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
    f.admin.setReplaceBroken(true);
    f.admin.eventFields()->timingSection()->apply();
    f.settle();
    REQUIRE_FALSE(f.admin.eventBroken());
}

// The menu holds the tick, so another event and a new PIN read it there, as every page's save does.
TEST_CASE("another event and a new PIN go over a broken box.json only with the tick", "[admin]")
{
    AdminRig f{[](const fs::path &root) {
        writeText(root / "box.json", R"({"admin_pin": "2468", "phone_download": {"address": "ftp://x"}})");
    }};
    REQUIRE(f.admin.unlock(QStringLiteral("2468")));
    REQUIRE(f.admin.boxBroken());
    const auto first = f.admin.currentEvent();

    SECTION("another event")
    {
        f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
        f.settle();
        REQUIRE(f.admin.currentEvent() == first);
        REQUIRE(f.admin.boxBroken());
        f.admin.setReplaceBroken(true);
        f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
        f.settle();
        REQUIRE(f.admin.currentEvent() != first);
        REQUIRE_FALSE(f.admin.boxBroken());
    }

    SECTION("a new PIN")
    {
        f.admin.setPin(QStringLiteral("1357"));
        f.settle();
        REQUIRE(f.admin.boxBroken());
        f.admin.setReplaceBroken(true);
        f.admin.setPin(QStringLiteral("1357"));
        f.settle();
        REQUIRE_FALSE(f.admin.boxBroken());
        REQUIRE(f.rig.controller.snapshot().box.admin_pin == "1357");
    }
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
    f.admin.eventFields()->setCountdown(5);
    auto &timing = *f.admin.eventFields()->timingSection();
    timing.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE(names_the_file());
    timing.discard();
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
    f.admin.setPin(QStringLiteral("1357"));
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
    // A new session is saved by its own page.
    auto &page = *sessions.sessionSection();
    page.setSessionId(sessions.add());
    page.apply();
    f.settle();
    page.setSessionId(sessions.add());
    page.apply();
    f.settle();
    REQUIRE(sessions.rowCount() == 3);
    REQUIRE(sessions.data(sessions.index(1), AdminSessionModel::SessionIdRole).toString() ==
            QStringLiteral("session-1"));
    REQUIRE(sessions.data(sessions.index(2), AdminSessionModel::SessionIdRole).toString() ==
            QStringLiteral("session-2"));
    // A move and a removal are saved at once.
    sessions.move(2, 0);
    f.settle();
    sessions.remove(1);
    f.settle();
    REQUIRE(sessions.listSection()->problems().isEmpty());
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
    REQUIRE(status.data(status.index(0), Pbox::Ui::DeviceStatusModel::HealthRole).toInt() == 2);
}

TEST_CASE("the status names the kinds in error", "[admin]")
{
    AdminRig f;
    const auto &status = *f.admin.status();
    REQUIRE(status.errorKinds().isEmpty());
    QSignalSpy changed{&status, &Pbox::Ui::DeviceStatusModel::errorKindsChanged};
    f.rig.fakes.built.back().printer->setHealth(Pbox::DeviceHealth::Error);
    f.settle();
    REQUIRE(status.errorKinds() == QVariantList{static_cast<int>(Pbox::DeviceKind::Printer)});
    REQUIRE(changed.count() == 1);
    // A report that keeps the same kinds in error says nothing new.
    f.admin.refreshStatus();
    REQUIRE(changed.count() == 1);
    f.rig.fakes.built.back().printer->setHealth(Pbox::DeviceHealth::Ok);
    f.settle();
    REQUIRE(status.errorKinds().isEmpty());
    REQUIRE(changed.count() == 2);
}

TEST_CASE("the guest warnings reach the status with their hints", "[admin]")
{
    AdminRig f;
    REQUIRE(f.admin.guestWarnings().isEmpty());
    QSignalSpy changed{&f.admin, &AdminViewModel::guestWarningsChanged};
    const Pbox::GuestWarning warning{
        .id = "storage.saves-failing",
        .importance = Pbox::WarningImportance::Critical,
        .text =
            PBOX_WARNING_TEXT("EventStorage", "Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid."),
        .staff_hint = PBOX_WARNING_TEXT("EventStorage",
                                        "Den Speicher prüfen: Steckt der USB-Stick, ist er voll? Bis dahin gehen "
                                        "neue Fotos verloren.")};
    f.rig.fakes.built.back().storage->setWarnings({warning});
    f.settle();
    const auto shown = f.admin.guestWarnings();
    REQUIRE(shown.size() == 1);
    const auto entry = shown.front().toMap();
    REQUIRE(entry.value("id") == "storage.saves-failing");
    REQUIRE(entry.value("text") == "Fotos werden nicht mehr gespeichert. Bitte sagt dem Personal Bescheid.");
    REQUIRE(entry.value("hint") ==
            "Den Speicher prüfen: Steckt der USB-Stick, ist er voll? Bis dahin gehen neue Fotos verloren.");
    REQUIRE(changed.count() == 1);
    // The same set again says nothing new.
    f.rig.fakes.built.back().storage->setWarnings({warning});
    f.settle();
    REQUIRE(changed.count() == 1);
}

TEST_CASE("rows in error come first", "[admin]")
{
    AdminRig f;
    const auto &status = *f.admin.status();
    f.rig.fakes.built.back().printer->setHealth(Pbox::DeviceHealth::Error);
    f.settle();
    REQUIRE(status.data(status.index(0), Pbox::Ui::DeviceStatusModel::KindRole).toInt() ==
            static_cast<int>(Pbox::DeviceKind::Printer));
    REQUIRE(status.data(status.index(1), Pbox::Ui::DeviceStatusModel::KindRole).toInt() ==
            static_cast<int>(Pbox::DeviceKind::Camera));
}

TEST_CASE("the top bar names the saved event", "[admin]")
{
    AdminRig f;
    REQUIRE(f.admin.eventName() == QStringLiteral("Mein Event"));
    f.admin.eventFields()->setName(QStringLiteral("Neu"));
    REQUIRE(f.admin.eventName() == QStringLiteral("Mein Event"));
    f.admin.eventFields()->detailsSection()->apply();
    f.settle();
    REQUIRE(f.admin.eventName() == QStringLiteral("Neu"));
}

TEST_CASE("the tick to replace a broken file goes with the lock", "[admin]")
{
    AdminRig f;
    REQUIRE_FALSE(f.admin.replaceBroken());
    QSignalSpy changed{&f.admin, &AdminViewModel::replaceBrokenChanged};
    f.admin.setReplaceBroken(true);
    REQUIRE(f.admin.replaceBroken());
    f.admin.setReplaceBroken(true);
    REQUIRE(changed.count() == 1);
    f.admin.lock();
    REQUIRE_FALSE(f.admin.replaceBroken());
    REQUIRE(changed.count() == 2);
}

TEST_CASE("a new PIN takes effect at once", "[admin]")
{
    AdminRig f;
    f.admin.setPin(QStringLiteral("1357"));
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
    f.admin.createEvent(QStringLiteral("Hochzeit"), QString{});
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

namespace
{
constexpr std::string_view kThreeSlots =
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="150mm" height="100mm" viewBox="0 0 150 100">)"
    R"(<image id="a" x="0" y="0" width="40" height="100"/>)"
    R"(<image id="b" x="50" y="0" width="40" height="100"/>)"
    R"(<image id="c" x="100" y="0" width="40" height="100"/></svg>)";

// A collage the rig's event folder has a template for.
void useCollage(AdminRig &f)
{
    Pbox::Testing::writeText(f.rig.dir.path() / "events" / f.rig.controller.snapshot().event_id / "templates" / "a.svg",
                             kThreeSlots);
    f.admin.collage()->useTemplate(0, QStringLiteral("templates/a.svg"));
    f.settle();
}

QStringList listOf(const AdminSessionModel &sessions, int role)
{
    return sessions.data(sessions.index(0), role).toStringList();
}
} // namespace

TEST_CASE("picking a template makes the session a collage with all its slots", "[admin][collage]")
{
    AdminRig f;
    useCollage(f);
    auto &sessions = *f.admin.sessions();
    const QStringList all{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::IsCollageRole).toBool());
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::TemplateRole).toString() ==
            QStringLiteral("templates/a.svg"));
    REQUIRE(listOf(sessions, AdminSessionModel::SlotsRole) == all);
    REQUIRE(listOf(sessions, AdminSessionModel::AvailableSlotsRole) == all);
    auto &section = openSession(f);
    section.apply();
    f.settle();
    REQUIRE(section.fieldProblems().isEmpty());
    REQUIRE(f.admin.fieldProblems().isEmpty());
    const auto saved = f.rig.controller.snapshot().event.sessions.front();
    REQUIRE(saved.collage.has_value());
    REQUIRE(saved.collage->template_file == std::filesystem::path{"templates/a.svg"});
    REQUIRE(saved.collage->slots == std::vector<std::string>{"a", "b", "c"});
}

TEST_CASE("a slot can be left out and the order changed", "[admin][collage]")
{
    AdminRig f;
    useCollage(f);
    auto &sessions = *f.admin.sessions();
    const QStringList chosen{QStringLiteral("c"), QStringLiteral("a")};
    REQUIRE(sessions.setData(sessions.index(0), chosen, AdminSessionModel::SlotsRole));
    REQUIRE(listOf(sessions, AdminSessionModel::SlotsRole) == chosen);
    // The one left out stays on offer.
    REQUIRE(listOf(sessions, AdminSessionModel::AvailableSlotsRole).size() == 3);
    openSession(f).apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.sessions.front().collage->slots == std::vector<std::string>{"c", "a"});
}

TEST_CASE("the capture mode belongs to a collage", "[admin][collage]")
{
    AdminRig f;
    auto &sessions = *f.admin.sessions();
    REQUIRE_FALSE(sessions.setData(sessions.index(0), 1, AdminSessionModel::CaptureModeRole));
    REQUIRE_FALSE(sessions.setData(sessions.index(0), QStringList{QStringLiteral("a")}, AdminSessionModel::SlotsRole));
    useCollage(f);
    REQUIRE(sessions.setData(sessions.index(0), 1, AdminSessionModel::CaptureModeRole));
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::CaptureModeRole).toInt() == 1);
    REQUIRE_FALSE(sessions.setData(sessions.index(0), 7, AdminSessionModel::CaptureModeRole));
    openSession(f).apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.sessions.front().collage->capture == Pbox::CaptureMode::Manual);
}

TEST_CASE("no template ends the collage", "[admin][collage]")
{
    AdminRig f;
    useCollage(f);
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QString{}, AdminSessionModel::TemplateRole));
    REQUIRE_FALSE(sessions.data(sessions.index(0), AdminSessionModel::IsCollageRole).toBool());
    REQUIRE(listOf(sessions, AdminSessionModel::SlotsRole).isEmpty());
    REQUIRE(listOf(sessions, AdminSessionModel::AvailableSlotsRole).isEmpty());
    openSession(f).apply();
    f.settle();
    REQUIRE_FALSE(f.rig.controller.snapshot().event.sessions.front().collage.has_value());
}

TEST_CASE("a saved collage reads its slots again and keeps the chosen ones", "[admin][collage]")
{
    AdminRig f;
    useCollage(f);
    auto &sessions = *f.admin.sessions();
    const QStringList chosen{QStringLiteral("b")};
    REQUIRE(sessions.setData(sessions.index(0), chosen, AdminSessionModel::SlotsRole));
    openSession(f).apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.sessions.front().collage->slots == std::vector<std::string>{"b"});
    // The template stayed the same, so the list on offer still holds.
    REQUIRE(listOf(sessions, AdminSessionModel::AvailableSlotsRole).size() == 3);
    f.admin.collage()->readTemplateSlots(0);
    f.settle();
    REQUIRE(listOf(sessions, AdminSessionModel::AvailableSlotsRole).size() == 3);
    REQUIRE(listOf(sessions, AdminSessionModel::SlotsRole) == chosen);
}

TEST_CASE("a template that cannot be read is a problem", "[admin][collage]")
{
    AdminRig f;
    f.admin.collage()->useTemplate(0, QStringLiteral("templates/gone.svg"));
    f.settle();
    REQUIRE_FALSE(f.admin.collage()->problem().isEmpty());
    REQUIRE(f.admin.collage()->session() == QStringLiteral("single"));
    REQUIRE(listOf(*f.admin.sessions(), AdminSessionModel::SlotsRole).isEmpty());
}

TEST_CASE("an answer for a template picked over meanwhile changes nothing", "[admin][collage]")
{
    AdminRig f;
    const auto folder = f.rig.dir.path() / "events" / f.rig.controller.snapshot().event_id / "templates";
    Pbox::Testing::writeText(folder / "a.svg", kThreeSlots);
    Pbox::Testing::writeText(
        folder / "b.svg",
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="10mm" height="10mm"><image id="only" width="5" height="5"/></svg>)");
    f.admin.collage()->useTemplate(0, QStringLiteral("templates/a.svg"));
    f.admin.collage()->useTemplate(0, QStringLiteral("templates/b.svg"));
    f.settle();
    REQUIRE(listOf(*f.admin.sessions(), AdminSessionModel::SlotsRole) == QStringList{QStringLiteral("only")});
}

TEST_CASE("a preview gets a new address each time and goes with a reload", "[admin][collage]")
{
    AdminRig f;
    Pbox::Ui::CollagePreviewProvider previews;
    f.admin.collage()->setPreviews(&previews);
    useCollage(f);
    f.admin.collage()->previewSession(0);
    REQUIRE(f.admin.collage()->previewing());
    // One at a time, because each renders the whole collage.
    f.admin.collage()->previewSession(0);
    f.settle();
    REQUIRE_FALSE(f.admin.collage()->previewing());
    REQUIRE(f.admin.collage()->session() == QStringLiteral("single"));
    REQUIRE(f.admin.collage()->problem().isEmpty());
    const auto first = f.admin.collage()->preview();
    REQUIRE(first.startsWith(QStringLiteral("image://collage-preview/")));
    QSize size;
    const auto image = previews.requestImage(first.section(QLatin1Char('/'), -1), &size, {});
    REQUIRE_FALSE(image.isNull());
    REQUIRE(std::max(size.width(), size.height()) <= 800);
    f.admin.collage()->previewSession(0);
    f.settle();
    REQUIRE(f.admin.collage()->preview() != first);
    // The session page's save reads the session again.
    auto &section = *f.admin.sessions()->sessionSection();
    section.setSessionId(QStringLiteral("single"));
    section.apply();
    f.settle();
    REQUIRE_FALSE(section.changed());
    REQUIRE(f.admin.collage()->preview().isEmpty());
    REQUIRE(f.admin.collage()->session().isEmpty());
}

TEST_CASE("a collage whose slots cannot be filled is a problem in the preview", "[admin][collage]")
{
    AdminRig f;
    useCollage(f);
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), QStringList{QStringLiteral("nope")}, AdminSessionModel::SlotsRole));
    f.admin.collage()->previewSession(0);
    f.settle();
    REQUIRE(f.admin.collage()->problem().contains(QStringLiteral("nope")));
    REQUIRE(f.admin.collage()->preview().isEmpty());
}

TEST_CASE("a locked menu picks no template and makes no preview", "[admin][collage]")
{
    AdminRig f;
    f.admin.lock();
    f.admin.collage()->useTemplate(0, QStringLiteral("templates/a.svg"));
    f.admin.collage()->readTemplateSlots(0);
    f.admin.collage()->previewSession(0);
    f.settle();
    REQUIRE_FALSE(f.admin.sessions()->data(f.admin.sessions()->index(0), AdminSessionModel::IsCollageRole).toBool());
    REQUIRE_FALSE(f.admin.collage()->previewing());
}

TEST_CASE("a picked template takes the last answer with it", "[admin][collage]")
{
    AdminRig f;
    Pbox::Ui::CollagePreviewProvider previews;
    f.admin.collage()->setPreviews(&previews);
    useCollage(f);

    SECTION("a preview of the template before")
    {
        f.admin.collage()->previewSession(0);
        f.settle();
        REQUIRE_FALSE(f.admin.collage()->preview().isEmpty());
        f.admin.collage()->useTemplate(0, QStringLiteral("templates/a.svg"));
        REQUIRE(f.admin.collage()->preview().isEmpty());
    }

    SECTION("a problem with the template before")
    {
        f.admin.collage()->useTemplate(0, QStringLiteral("templates/gone.svg"));
        f.settle();
        REQUIRE_FALSE(f.admin.collage()->problem().isEmpty());
        f.admin.collage()->useTemplate(0, QStringLiteral("templates/a.svg"));
        f.settle();
        REQUIRE(f.admin.collage()->problem().isEmpty());
        REQUIRE(listOf(*f.admin.sessions(), AdminSessionModel::SlotsRole).size() == 3);
    }
}

TEST_CASE("a preview still on its way shows nothing after a discard", "[admin][collage]")
{
    AdminRig f;
    Pbox::Ui::CollagePreviewProvider previews;
    f.admin.collage()->setPreviews(&previews);
    useCollage(f);
    f.admin.collage()->previewSession(0);
    REQUIRE(f.admin.collage()->previewing());
    auto &section = *f.admin.sessions()->sessionSection();
    section.setSessionId(QStringLiteral("single"));
    section.discard();
    f.settle();
    REQUIRE_FALSE(f.admin.collage()->previewing());
    REQUIRE(f.admin.collage()->preview().isEmpty());
    REQUIRE(f.admin.collage()->session().isEmpty());
    REQUIRE(f.admin.collage()->problem().isEmpty());
}

TEST_CASE("another template keeps how the photos start and drops the slots", "[admin][collage]")
{
    AdminRig f;
    useCollage(f);
    auto &sessions = *f.admin.sessions();
    REQUIRE(sessions.setData(sessions.index(0), 1, AdminSessionModel::CaptureModeRole));
    REQUIRE(sessions.setData(sessions.index(0), QStringLiteral("templates/b.svg"), AdminSessionModel::TemplateRole));
    REQUIRE(sessions.data(sessions.index(0), AdminSessionModel::CaptureModeRole).toInt() == 1);
    REQUIRE(listOf(sessions, AdminSessionModel::SlotsRole).isEmpty());
    // The same file keeps what was chosen.
    REQUIRE(sessions.setData(sessions.index(0), QStringList{QStringLiteral("x")}, AdminSessionModel::SlotsRole));
    REQUIRE(sessions.setData(sessions.index(0), QStringLiteral("templates/b.svg"), AdminSessionModel::TemplateRole));
    REQUIRE(listOf(sessions, AdminSessionModel::SlotsRole) == QStringList{QStringLiteral("x")});
}

// The pages' tests run on stubs, which would not notice if a name on the real model changed.
TEST_CASE("the real models have the names the device pages use", "[admin]")
{
    AdminRig f;
    const auto hasProperty = [](const QObject &object, const char *name) {
        return object.metaObject()->indexOfProperty(name) >= 0;
    };
    const auto hasMethod = [](const QObject &object, const char *signature) {
        return object.metaObject()->indexOfMethod(signature) >= 0;
    };
    for (const auto *name : {"event",
                             "collage",
                             "camera",
                             "box",
                             "status",
                             "guestWarnings",
                             "sessions",
                             "importing",
                             "stickFolder",
                             "busy",
                             "eventName",
                             "replaceBroken",
                             "openSection",
                             "newEventProblem",
                             "newEventNameProblem"})
    {
        CAPTURE(name);
        REQUIRE(hasProperty(f.admin, name));
    }
    const auto &event = *f.admin.eventFields();
    for (const auto *name : {"name",
                             "date",
                             "countdown",
                             "previewDuration",
                             "printConfirmDelay",
                             "downloadDuration",
                             "shotPreviewDuration",
                             "nextShotTimeout",
                             "captureTimeout",
                             "paperColor",
                             "inkColor",
                             "accentColor",
                             "titleFont",
                             "detailsSection",
                             "timingSection",
                             "lookSection"})
    {
        CAPTURE(name);
        REQUIRE(hasProperty(event, name));
    }
    const auto &collage = *f.admin.collage();
    for (const auto *name : {"session", "preview", "problem", "previewing"})
    {
        CAPTURE(name);
        REQUIRE(hasProperty(collage, name));
    }
    for (const auto *name : {"listSection", "sessionSection"})
    {
        CAPTURE(name);
        REQUIRE(hasProperty(*f.admin.sessions(), name));
    }
    REQUIRE(hasProperty(*f.admin.sessions()->sessionSection(), "sessionId"));
    REQUIRE(hasProperty(*f.admin.box(), "keepPhotosOnCamera"));
    REQUIRE(hasProperty(*f.admin.box(), "printerSection"));
    const auto &section = *f.admin.box()->printerSection();
    for (const auto *name :
         {"label", "changed", "changedFields", "busy", "waitsForGuests", "problems", "fieldProblems"})
    {
        CAPTURE(name);
        REQUIRE(hasProperty(section, name));
    }
    REQUIRE(hasMethod(section, "apply()"));
    REQUIRE(hasMethod(section, "discard()"));
    REQUIRE(hasMethod(f.admin, "requestLeave()"));
    REQUIRE(hasMethod(f.admin, "answerLeave(int)"));
    REQUIRE(f.admin.metaObject()->indexOfSignal("leaveAllowed()") >= 0);
    REQUIRE(hasProperty(*f.admin.camera(), "keepingFails"));
    for (const auto *signature : {"useTemplate(int,QString)", "readTemplateSlots(int)", "previewSession(int)"})
    {
        CAPTURE(signature);
        REQUIRE(hasMethod(collage, signature));
    }
    const auto &camera = *f.admin.camera();
    for (const auto *name : {"settings", "problem", "section"})
    {
        CAPTURE(name);
        REQUIRE(hasProperty(camera, name));
    }
    for (const auto *signature : {"refresh()", "apply(QString,QString)", "focusNow()"})
    {
        CAPTURE(signature);
        REQUIRE(hasMethod(camera, signature));
    }
    auto &box = *f.admin.box();
    for (const auto *name : {"esphome", "storage", "buzzerIds"})
    {
        CAPTURE(name);
        REQUIRE(hasProperty(box, name));
    }
    REQUIRE(hasProperty(*box.esphome(), "hasLight"));
    REQUIRE(hasMethod(*box.esphome(), "add(int)"));
    REQUIRE(hasMethod(*box.esphome(), "remove(int)"));
    REQUIRE(hasMethod(*box.storage(), "add()"));
    REQUIRE(hasMethod(*box.storage(), "remove(int)"));
    REQUIRE(hasMethod(*box.storage(), "resend(int)"));
    REQUIRE(hasProperty(*f.admin.status(), "peripheralHealth"));
    REQUIRE(hasProperty(*f.admin.status(), "targetWaiting"));
    REQUIRE(hasProperty(*f.admin.status(), "errorKinds"));
    REQUIRE(hasMethod(f.admin, "refreshStatus()"));
    // The roles the delegates read and write.
    const auto namesOf = [](const QAbstractItemModel &model) { return model.roleNames().values(); };
    const auto sessions = namesOf(*f.admin.sessions());
    for (const auto *role : {"slots", "availableSlots", "captureMode", "templateFile", "triggers", "isCollage"})
    {
        CAPTURE(role);
        REQUIRE(sessions.contains(QByteArray{role}));
    }
    const auto targets = namesOf(*box.storage());
    for (const auto *role : {"targetId", "url", "user", "password", "caFile", "saved"})
    {
        CAPTURE(role);
        REQUIRE(targets.contains(QByteArray{role}));
    }
    const auto devices = namesOf(*box.esphome());
    for (const auto *role : {"deviceId", "kind", "url", "saved"})
    {
        CAPTURE(role);
        REQUIRE(devices.contains(QByteArray{role}));
    }
}

TEST_CASE("the other timings reach the event", "[admin]")
{
    AdminRig f;
    auto &event = *f.admin.eventFields();
    event.setDownloadDuration(90);
    event.setShotPreviewDuration(4);
    event.setNextShotTimeout(30);
    event.setCaptureTimeout(25);
    event.timingSection()->apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().event;
    REQUIRE(saved.download_duration == 90s);
    REQUIRE(saved.shot_preview_duration == 4s);
    REQUIRE(saved.next_shot_timeout == 30s);
    REQUIRE(saved.capture_timeout == 25s);
    REQUIRE(event.downloadDuration() == 90);
}

TEST_CASE("the look is edited like the rest of the event", "[admin]")
{
    AdminRig f;
    auto &event = *f.admin.eventFields();
    event.setPaperColor(QColor{0x11, 0x22, 0x33});
    event.setTitleFont(QStringLiteral("fonts/schoen.ttf"));
    event.lookSection()->apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().event.theme;
    REQUIRE(saved.paper.rgb == 0x112233);
    REQUIRE(saved.title_font == std::filesystem::path{"fonts/schoen.ttf"});
    REQUIRE(event.paperColor() == QColor{0x11, 0x22, 0x33});
    event.setTitleFont(QString{});
    event.lookSection()->apply();
    f.settle();
    REQUIRE_FALSE(f.rig.controller.snapshot().event.theme.title_font.has_value());
}

TEST_CASE("a picked font lands in the event's folder", "[admin][import]")
{
    AdminRig f;
    const auto source = f.rig.dir.path() / "schoen.ttf";
    fs::copy_file(PBOX_QTBRIDGE_TEST_FONT, source);
    QSignalSpy imported{&f.admin, &AdminViewModel::imported};
    f.admin.importFile(QUrl::fromLocalFile(QString::fromStdString(source.string())), 2);
    f.settle();
    REQUIRE(imported.count() == 1);
    REQUIRE(imported.front().front().toString() == QStringLiteral("fonts/schoen.ttf"));
    REQUIRE(fs::is_regular_file(f.rig.dir.path() / "events" / f.rig.controller.snapshot().event_id / "fonts" /
                                "schoen.ttf"));
}

namespace
{
// The menu on the printer page, as the overlay sets it.
Pbox::Ui::AdminSection &openPrinter(AdminRig &f)
{
    auto &section = *f.admin.box()->printerSection();
    f.admin.setOpenSection(&section);
    return section;
}

void editPrinter(AdminRig &f, const QString &destination = QStringLiteral("selphy"))
{
    f.admin.box()->setPrinterEnabled(true);
    f.admin.box()->setPrinterDestination(destination);
}
} // namespace

TEST_CASE("leaving an unchanged page asks nothing", "[admin][leave]")
{
    AdminRig f;
    openPrinter(f);
    REQUIRE(f.admin.requestLeave());
}

TEST_CASE("leaving a changed page asks", "[admin][leave]")
{
    AdminRig f;
    openPrinter(f);
    editPrinter(f);
    REQUIRE_FALSE(f.admin.requestLeave());
    f.settle();
    REQUIRE_FALSE(f.rig.controller.snapshot().box.printer.has_value());
}

TEST_CASE("Zurück keeps everything", "[admin][leave]")
{
    AdminRig f;
    auto &section = openPrinter(f);
    editPrinter(f);
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(0);
    f.settle();
    REQUIRE(allowed.count() == 0);
    REQUIRE(section.changed());
}

TEST_CASE("Verwerfen discards and lets the menu go", "[admin][leave]")
{
    AdminRig f;
    auto &section = openPrinter(f);
    editPrinter(f);
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(1);
    REQUIRE(allowed.count() == 1);
    REQUIRE_FALSE(section.changed());
}

TEST_CASE("Übernehmen lets the menu go once the part is saved", "[admin][leave]")
{
    AdminRig f;
    openPrinter(f);
    editPrinter(f);
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(2);
    REQUIRE(allowed.count() == 0);
    f.settle();
    REQUIRE(allowed.count() == 1);
    REQUIRE(f.rig.controller.snapshot().box.printer.has_value());
}

TEST_CASE("a refused save keeps the menu on the page", "[admin][leave]")
{
    AdminRig f;
    openPrinter(f);
    editPrinter(f, QString{});
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(2);
    f.settle();
    REQUIRE(allowed.count() == 0);
}

TEST_CASE("a refused Übernehmen, then a good save from the bar, stays on the page", "[admin][leave]")
{
    AdminRig f;
    auto &section = openPrinter(f);
    editPrinter(f, QString{});
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(2);
    f.settle();
    f.admin.box()->setPrinterDestination(QStringLiteral("selphy"));
    section.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().box.printer.has_value());
    REQUIRE(allowed.count() == 0);
}

TEST_CASE("leaveAllowed comes after the saved state", "[admin][leave]")
{
    AdminRig f;
    auto &section = openPrinter(f);
    editPrinter(f);
    bool seen_changed{true};
    bool seen_saved{false};
    QObject::connect(&f.admin, &AdminViewModel::leaveAllowed, &f.admin, [&] {
        seen_changed = section.changed();
        seen_saved = f.rig.controller.snapshot().box.printer.has_value() and f.admin.saved().box.printer.has_value();
    });
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(2);
    f.settle();
    REQUIRE_FALSE(seen_changed);
    REQUIRE(seen_saved);
}

TEST_CASE("a new PIN being saved does not open the way out", "[admin][leave]")
{
    AdminRig f;
    openPrinter(f);
    editPrinter(f);
    f.admin.setPin(QStringLiteral("2468"));
    REQUIRE(f.admin.busy());
    REQUIRE_FALSE(f.admin.requestLeave());
}

TEST_CASE("the idle lock discards the open section", "[admin][leave]")
{
    AdminRig f{{}, 50ms};
    REQUIRE(f.admin.unlock(QString{}));
    auto &section = openPrinter(f);
    editPrinter(f);
    REQUIRE(section.changed());
    QElapsedTimer waited;
    waited.start();
    while (f.admin.unlocked() and waited.elapsed() < 2000)
    {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
    REQUIRE_FALSE(f.admin.unlocked());
    REQUIRE_FALSE(section.changed());
}

TEST_CASE("a lock while Übernehmen waits leaves nowhere", "[admin][leave]")
{
    AdminRig f;
    openPrinter(f);
    f.startGuestSession();
    editPrinter(f);
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(2);
    f.settle();
    REQUIRE(f.admin.busy());
    f.admin.lock();
    f.finishGuestSession();
    REQUIRE_FALSE(f.admin.busy());
    REQUIRE(f.rig.controller.snapshot().box.printer.has_value());
    REQUIRE(allowed.count() == 0);
}

TEST_CASE("a leave asked while the open section saves goes at once", "[admin][leave]")
{
    AdminRig f;
    openPrinter(f);
    f.startGuestSession();
    editPrinter(f);
    QSignalSpy allowed{&f.admin, &AdminViewModel::leaveAllowed};
    REQUIRE_FALSE(f.admin.requestLeave());
    f.admin.answerLeave(2);
    f.settle();
    REQUIRE(f.admin.busy());
    REQUIRE(f.admin.requestLeave());
    f.finishGuestSession();
    REQUIRE_FALSE(f.admin.busy());
    REQUIRE(f.rig.controller.snapshot().box.printer.has_value());
    REQUIRE(allowed.count() == 0);
}
