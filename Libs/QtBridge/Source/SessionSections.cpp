// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/SessionSections.hpp"
#include <algorithm>
#include <cstddef>
#include <ranges>
#include <utility>
#include <vector>
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Ui/AdminSessionModel.hpp"

DEFINE_LOGGER(admin);

namespace Pbox::Ui
{
namespace
{
const SessionSettings *savedSession(const SettingsSnapshot &saved, const std::string &id)
{
    const auto &sessions = saved.event.sessions;
    const auto found = std::ranges::find(sessions, id, &SessionSettings::id);
    return found != sessions.end() ? &*found : nullptr;
}

std::size_t savedRow(const SettingsSnapshot &saved, const std::string &id)
{
    const auto &sessions = saved.event.sessions;
    return static_cast<std::size_t>(std::ranges::find(sessions, id, &SessionSettings::id) - sessions.begin());
}

bool isSaved(const SettingsSnapshot &saved, const std::string &id)
{
    return savedSession(saved, id) != nullptr;
}

// Problems name a session's fields by its row, as the settings' checks do.
QStringList sessionDifferences(std::size_t row, const SessionSettings &saved, const SessionSettings &draft)
{
    QStringList fields;
    const auto compare = [&fields, row](bool same, const char *field) {
        if (not same)
        {
            fields.append(QStringLiteral("sessions[%1].%2").arg(row).arg(QLatin1StringView{field}));
        }
    };
    compare(saved.name == draft.name, "name");
    compare(saved.color == draft.color, "color");
    compare(saved.print == draft.print, "print");
    compare(saved.max_copies == draft.max_copies, "max_copies");
    compare(saved.triggers == draft.triggers, "triggers");
    compare(saved.collage == draft.collage, "collage");
    return fields;
}

// Problems point at rows by their place, so a change to the rows makes them wrong.
void forgetRowProblemsOnMoves(AdminSection &section, AdminSessionModel &draft)
{
    const auto forget = [&section] {
        section.forgetProblemsWhere(
            [](const SettingsProblem &problem) { return problem.field.starts_with("sessions["); });
    };
    QObject::connect(&draft, &QAbstractItemModel::rowsInserted, &section, forget);
    QObject::connect(&draft, &QAbstractItemModel::rowsRemoved, &section, forget);
    QObject::connect(&draft, &QAbstractItemModel::rowsMoved, &section, forget);
}

// Every change of the rows may change what differs from saved.
template <typename Changed>
void followDraft(QObject &section, AdminSessionModel &draft, Changed changed)
{
    QObject::connect(&draft, &QAbstractItemModel::dataChanged, &section, changed);
    QObject::connect(&draft, &QAbstractItemModel::rowsInserted, &section, changed);
    QObject::connect(&draft, &QAbstractItemModel::rowsRemoved, &section, changed);
    QObject::connect(&draft, &QAbstractItemModel::rowsMoved, &section, changed);
    QObject::connect(&draft, &QAbstractItemModel::modelReset, &section, changed);
}
} // namespace

SessionListSection::SessionListSection(AdminSessionModel &draft, SectionHost &host, QObject *parent)
    : AdminSection{tr("Sessions"), SettingsFile::Event, true, host, parent}
    , draft_{draft}
{
    followDraft(*this, draft_, [this] { draftChanged(); });
    forgetRowProblemsOnMoves(*this, draft_);
}

void SessionListSection::saveAtOnce()
{
    LOG_TRACE_L1(logger_admin(), "The session list saves its rows at once");
    apply();
    if (saving())
    {
        return;
    }
    // The save could not start, so the rows show what is saved again, next to the reason.
    LOG_TRACE_L1(logger_admin(), "The session list could not save, its rows go back as saved");
    draft_.resetOrder(host().saved().event.sessions);
}

QStringList SessionListSection::differences(const SettingsSnapshot &saved) const
{
    // A new session is its own page's to save, so the list compares only the saved ones.
    auto kept = draft_.sessions() |
                std::views::filter([&saved](const SessionSettings &session) { return isSaved(saved, session.id); });
    if (std::ranges::equal(kept, saved.event.sessions, {}, &SessionSettings::id, &SessionSettings::id))
    {
        return {};
    }
    return {QStringLiteral("sessions")};
}

void SessionListSection::save(const SettingsSnapshot &saved)
{
    auto event = saved.event;
    event.sessions.clear();
    // Each session keeps its saved fields, because they are its own page's to change. A new one waits for its page.
    for (const auto &session : draft_.sessions())
    {
        if (const auto *before = savedSession(saved, session.id); before != nullptr)
        {
            event.sessions.push_back(*before);
        }
    }
    LOG_TRACE_L1(logger_admin(), "The session list hands {} sessions to the menu", event.sessions.size());
    host().saveEvent(*this, std::move(event));
}

void SessionListSection::load(const SettingsSnapshot &saved)
{
    draft_.resetOrder(saved.event.sessions);
}

bool SessionListSection::savesAtOnce() const
{
    return true;
}

SessionSection::SessionSection(AdminSessionModel &draft, SectionHost &host, QObject *parent)
    : AdminSection{tr("Session"), SettingsFile::Event, true, host, parent}
    , draft_{draft}
{
    followDraft(*this, draft_, [this] { draftChanged(); });
    forgetRowProblemsOnMoves(*this, draft_);
    // A save may rename the session.
    connect(&host, &SectionHost::settingsChanged, this, &SessionSection::updateLabel);
}

QString SessionSection::sessionId() const
{
    return QString::fromStdString(session_id_);
}

void SessionSection::setSessionId(const QString &id)
{
    auto wanted = id.toStdString();
    if (wanted == session_id_)
    {
        return;
    }
    LOG_TRACE_L1(logger_admin(), "The session page now shows '{}'", wanted);
    session_id_ = std::move(wanted);
    forgetProblemsWhere([](const SettingsProblem &) { return true; });
    updateLabel();
    Q_EMIT sessionIdChanged();
    draftChanged();
}

QStringList SessionSection::differences(const SettingsSnapshot &saved) const
{
    const int row = draft_.rowOf(session_id_);
    if (session_id_.empty() or row < 0)
    {
        return {};
    }
    const auto *before = savedSession(saved, session_id_);
    // A new session is unsaved as a whole.
    if (before == nullptr)
    {
        return {QStringLiteral("sessions[%1]").arg(row)};
    }
    return sessionDifferences(savedRow(saved, session_id_), *before, draft_.sessions()[static_cast<std::size_t>(row)]);
}

void SessionSection::save(const SettingsSnapshot &saved)
{
    const int row = draft_.rowOf(session_id_);
    if (row < 0)
    {
        return;
    }
    auto event = saved.event;
    const auto &session = draft_.sessions()[static_cast<std::size_t>(row)];
    if (not isSaved(saved, session_id_))
    {
        // A new session joins the event with its fields in this one save.
        LOG_TRACE_L1(logger_admin(),
                     "The page of the new session '{}' adds it to the event at row {}",
                     session_id_,
                     event.sessions.size());
        event.sessions.push_back(session);
        host().saveEvent(*this, std::move(event));
        return;
    }
    const auto place = savedRow(saved, session_id_);
    event.sessions[place] = session;
    LOG_TRACE_L1(logger_admin(), "The page of session '{}' hands it to the menu at row {}", session_id_, place);
    host().saveEvent(*this, std::move(event));
}

void SessionSection::load(const SettingsSnapshot &saved)
{
    if (const auto *session = savedSession(saved, session_id_); session != nullptr)
    {
        draft_.resetSession(*session);
    }
}

void SessionSection::revert(const SettingsSnapshot &saved)
{
    if (not session_id_.empty() and not isSaved(saved, session_id_))
    {
        LOG_TRACE_L1(logger_admin(), "The new session '{}' is dropped without being saved", session_id_);
        draft_.removeDraft(draft_.rowOf(session_id_));
        return;
    }
    load(saved);
}

void SessionSection::updateLabel()
{
    if (session_id_.empty())
    {
        setLabel(tr("Session"));
        return;
    }
    // A new session has no saved name yet, so it shows the name it started with.
    const auto *session = savedSession(host().saved(), session_id_);
    const int row = draft_.rowOf(session_id_);
    QString name = QString::fromStdString(session_id_);
    if (session != nullptr)
    {
        name = QString::fromStdString(session->name);
    }
    else if (row >= 0)
    {
        name = QString::fromStdString(draft_.sessions()[static_cast<std::size_t>(row)].name);
    }
    setLabel(tr("Session „%1“").arg(name));
}
} // namespace Pbox::Ui
