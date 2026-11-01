// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminViewModel.hpp"
#include <QDate>
#include <QVariantMap>
#include <cstdint>
#include <utility>
#include <Pbox/Logging/LogBuffer.hpp>

namespace Pbox::Ui
{
namespace
{
using namespace std::chrono_literals;

// The menu closes on its own after this, so a box left open does not stay open to guests.
constexpr auto kIdleTimeout = 5min;
constexpr int kWrongPinsBeforeLock = 5;
constexpr auto kPinLock = 30s;

// Every PIN takes as long to compare, so the time it takes says nothing about its digits.
bool samePin(const std::string &typed, const std::string &expected)
{
    std::uint8_t difference = typed.size() == expected.size() ? 0 : 1;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        const char typed_digit = i < typed.size() ? typed[i] : '\0';
        difference |= static_cast<std::uint8_t>(typed_digit ^ expected[i]);
    }
    return difference == 0;
}

QString dateText(const std::optional<std::chrono::year_month_day> &date)
{
    if (not date.has_value())
    {
        return {};
    }
    return QDate{static_cast<int>(date->year()),
                 static_cast<int>(static_cast<unsigned>(date->month())),
                 static_cast<int>(static_cast<unsigned>(date->day()))}
        .toString(Qt::ISODate);
}
} // namespace

AdminViewModel::AdminViewModel(BoxController &controller, Clock clock, QObject *parent)
    : QObject{parent}
    , controller_{controller}
    , clock_{std::move(clock)}
    , dispatcher_{this}
    , sessions_{this}
    , status_{this}
{
    lock_tick_.setInterval(1000);
    connect(&lock_tick_, &QTimer::timeout, this, [this] {
        if (lockedSeconds() == 0)
        {
            lock_tick_.stop();
        }
        Q_EMIT lockedSecondsChanged();
    });
    idle_.setSingleShot(true);
    idle_.setInterval(std::chrono::duration_cast<std::chrono::milliseconds>(kIdleTimeout));
    connect(&idle_, &QTimer::timeout, this, &AdminViewModel::lock);
    // Late reports after this view model is gone are dropped by the dispatcher.
    controller_.setStatusObserver(
        [dispatcher = dispatcher_, this] { dispatcher.post([this] { status_.setRows(controller_.status()); }); });
    controller_.photobox().addObserver([dispatcher = dispatcher_, this](const GuestState &state) {
        dispatcher.post([this, paused = state.paused] { setPaused(paused); });
    });
    status_.setRows(controller_.status());
    reload();
}

AdminViewModel::~AdminViewModel()
{
    // The controller completes every change it still had once it shut down.
    stdexec::sync_wait(scope_.on_empty());
}

bool AdminViewModel::unlocked() const
{
    return unlocked_;
}

bool AdminViewModel::pinSet() const
{
    return not saved_.box.admin_pin.empty();
}

int AdminViewModel::lockedSeconds() const
{
    const auto left = locked_until_ - clock_();
    if (left <= std::chrono::steady_clock::duration::zero())
    {
        return 0;
    }
    return static_cast<int>(std::chrono::ceil<std::chrono::seconds>(left).count());
}

bool AdminViewModel::busy() const
{
    return busy_;
}

bool AdminViewModel::waitingForGuests() const
{
    return busy_ and paused_;
}

bool AdminViewModel::boxBroken() const
{
    return saved_.box_broken;
}

QString AdminViewModel::eventName() const
{
    return QString::fromStdString(draft_.name);
}

void AdminViewModel::setEventName(const QString &name)
{
    touch();
    draft_.name = name.toStdString();
    Q_EMIT draftChanged();
}

QString AdminViewModel::eventDate() const
{
    return dateText(draft_.date);
}

void AdminViewModel::setEventDate(const QString &date)
{
    touch();
    if (date.isEmpty())
    {
        draft_.date.reset();
    }
    else
    {
        const auto parsed = QDate::fromString(date, Qt::ISODate);
        // A half typed date keeps the last good one, and the field says what is wrong.
        if (not parsed.isValid())
        {
            setProblems(
                {{.file = {}, .line = std::nullopt, .field = "date", .message = "must be a date like 2026-11-14"}});
            return;
        }
        draft_.date = std::chrono::year{parsed.year()} / static_cast<unsigned>(parsed.month()) /
                      static_cast<unsigned>(parsed.day());
    }
    Q_EMIT draftChanged();
}

int AdminViewModel::countdown() const
{
    return static_cast<int>(draft_.countdown.count());
}

void AdminViewModel::setCountdown(int seconds)
{
    touch();
    draft_.countdown = std::chrono::seconds{seconds};
    Q_EMIT draftChanged();
}

int AdminViewModel::previewDuration() const
{
    return static_cast<int>(draft_.preview_duration.count());
}

void AdminViewModel::setPreviewDuration(int seconds)
{
    touch();
    draft_.preview_duration = std::chrono::seconds{seconds};
    Q_EMIT draftChanged();
}

int AdminViewModel::printConfirmDelay() const
{
    return static_cast<int>(draft_.print_confirm_delay.count());
}

void AdminViewModel::setPrintConfirmDelay(int seconds)
{
    touch();
    draft_.print_confirm_delay = std::chrono::seconds{seconds};
    Q_EMIT draftChanged();
}

AdminSessionModel *AdminViewModel::sessions()
{
    return &sessions_;
}

QVariantList AdminViewModel::events() const
{
    QVariantList events;
    for (const auto &event : saved_.events)
    {
        events.append(QVariantMap{{QStringLiteral("id"), QString::fromStdString(event.id)},
                                  {QStringLiteral("name"), QString::fromStdString(event.name)},
                                  {QStringLiteral("date"), dateText(event.date)}});
    }
    return events;
}

QString AdminViewModel::currentEvent() const
{
    return QString::fromStdString(saved_.event_id);
}

DeviceStatusModel *AdminViewModel::status()
{
    return &status_;
}

QStringList AdminViewModel::logLines() const
{
    return log_lines_;
}

QVariantList AdminViewModel::problems() const
{
    QVariantList problems;
    for (const auto &problem : problems_)
    {
        problems.append(QVariantMap{{QStringLiteral("field"), QString::fromStdString(problem.field)},
                                    {QStringLiteral("message"), QString::fromStdString(problem.message)}});
    }
    return problems;
}

bool AdminViewModel::unlock(const QString &pin)
{
    touch();
    if (lockedSeconds() > 0)
    {
        return false;
    }
    const auto &expected = saved_.box.admin_pin;
    // A fresh box has no PIN yet, so the admin opens and asks for one.
    if (expected.empty() or samePin(pin.toStdString(), expected))
    {
        wrong_pins_ = 0;
        if (not std::exchange(unlocked_, true))
        {
            Q_EMIT unlockedChanged();
        }
        return true;
    }
    if (++wrong_pins_ >= kWrongPinsBeforeLock)
    {
        wrong_pins_ = 0;
        locked_until_ = clock_() + kPinLock;
        lock_tick_.start();
        Q_EMIT lockedSecondsChanged();
    }
    return false;
}

void AdminViewModel::lock()
{
    idle_.stop();
    if (std::exchange(unlocked_, false))
    {
        Q_EMIT unlockedChanged();
    }
}

void AdminViewModel::applyEvent()
{
    touch();
    auto event = draft_;
    event.sessions = sessions_.sessions();
    run(controller_.applyEvent(std::move(event)));
}

void AdminViewModel::discard()
{
    touch();
    reload();
    setProblems({});
}

void AdminViewModel::switchEvent(const QString &id, bool replace_broken)
{
    touch();
    run(controller_.switchEvent(id.toStdString(), replace_broken ? BrokenFile::Replace : BrokenFile::Keep));
}

void AdminViewModel::createEvent(const QString &name, const QString &date, bool replace_broken)
{
    touch();
    std::optional<std::chrono::year_month_day> day;
    if (not date.isEmpty())
    {
        const auto parsed = QDate::fromString(date, Qt::ISODate);
        if (not parsed.isValid())
        {
            setProblems(
                {{.file = {}, .line = std::nullopt, .field = "date", .message = "must be a date like 2026-11-14"}});
            return;
        }
        day = std::chrono::year{parsed.year()} / static_cast<unsigned>(parsed.month()) /
              static_cast<unsigned>(parsed.day());
    }
    run(controller_.createEvent(name.toStdString(), day, replace_broken ? BrokenFile::Replace : BrokenFile::Keep));
}

void AdminViewModel::setPin(const QString &pin, bool replace_broken)
{
    touch();
    auto box = saved_.box;
    box.admin_pin = pin.toStdString();
    run(controller_.applyBox(std::move(box), replace_broken ? BrokenFile::Replace : BrokenFile::Keep));
}

void AdminViewModel::refreshLog()
{
    QStringList lines;
    for (const auto &line : recentLogLines())
    {
        lines.append(QString::fromStdString(line));
    }
    if (lines != log_lines_)
    {
        log_lines_ = std::move(lines);
        Q_EMIT logLinesChanged();
    }
}

QString AdminViewModel::problemFor(const QString &field) const
{
    const auto wanted = field.toStdString();
    for (const auto &problem : problems_)
    {
        if (problem.field == wanted)
        {
            return QString::fromStdString(problem.message);
        }
    }
    return {};
}

void AdminViewModel::touch()
{
    if (unlocked_)
    {
        idle_.start();
    }
}

void AdminViewModel::reload()
{
    saved_ = controller_.snapshot();
    draft_ = saved_.event;
    sessions_.setSessions(saved_.event.sessions);
    Q_EMIT settingsChanged();
    Q_EMIT draftChanged();
}

void AdminViewModel::run(ApplySender change)
{
    setBusy(true);
    scope_.spawn(
        std::move(change) |
        stdexec::then([dispatcher = dispatcher_, this](std::vector<SettingsProblem> problems) noexcept {
            dispatcher.post([this, problems = std::move(problems)]() mutable { finished(std::move(problems)); });
        }) |
        stdexec::upon_error([dispatcher = dispatcher_, this](std::exception_ptr) noexcept {
            dispatcher.post([this] {
                finished(
                    {{.file = {}, .line = std::nullopt, .field = {}, .message = "the change failed, see the log"}});
            });
        }) |
        stdexec::upon_stopped(
            [dispatcher = dispatcher_, this]() noexcept { dispatcher.post([this] { setBusy(false); }); }));
}

void AdminViewModel::finished(std::vector<SettingsProblem> problems)
{
    setBusy(false);
    // Saved values come back, so the admin shows what the box runs. Problems keep the edits for fixing.
    const auto snapshot = controller_.snapshot();
    const bool saved = problems.empty() or snapshot.event != saved_.event or snapshot.box != saved_.box or
                       snapshot.event_id != saved_.event_id;
    if (saved)
    {
        reload();
    }
    setProblems(std::move(problems));
}

void AdminViewModel::setProblems(std::vector<SettingsProblem> problems)
{
    if (problems != problems_)
    {
        problems_ = std::move(problems);
        Q_EMIT problemsChanged();
    }
}

void AdminViewModel::setBusy(bool busy)
{
    if (std::exchange(busy_, busy) != busy)
    {
        Q_EMIT busyChanged();
        Q_EMIT waitingForGuestsChanged();
    }
}

void AdminViewModel::setPaused(bool paused)
{
    if (std::exchange(paused_, paused) != paused)
    {
        Q_EMIT waitingForGuestsChanged();
    }
}
} // namespace Pbox::Ui
