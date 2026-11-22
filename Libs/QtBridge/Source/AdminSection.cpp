// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminSection.hpp"
#include <algorithm>
#include <utility>
#include <Pbox/Logging/Logger.hpp>
#include "ProblemMaps.hpp"

DEFINE_LOGGER(admin);

namespace Pbox::Ui
{
AdminSection::AdminSection(QString label, SettingsFile file, bool waits_for_guests, SectionHost &host, QObject *parent)
    : QObject{parent}
    , label_{std::move(label)}
    , file_{file}
    , waits_for_guests_{waits_for_guests}
    , host_{host}
{
    // Both change what the draft is compared with, or whether the file goes anyway.
    connect(&host_, &SectionHost::settingsChanged, this, &AdminSection::changedChanged);
    connect(&host_, &SectionHost::replaceBrokenChanged, this, &AdminSection::changedChanged);
    connect(&host_, &SectionHost::busyChanged, this, &AdminSection::busyChanged);
}

QString AdminSection::label() const
{
    return label_;
}

bool AdminSection::changed() const
{
    // A broken file the admin allows to replace is saved even without an edit, by a part with a save bar.
    return not differences(host_.saved()).isEmpty() or (not savesAtOnce() and host_.replaces(file_));
}

QStringList AdminSection::changedFields() const
{
    return differences(host_.saved());
}

bool AdminSection::busy() const
{
    return host_.busy();
}

bool AdminSection::waitsForGuests() const noexcept
{
    return waits_for_guests_;
}

QVariantList AdminSection::problems() const
{
    return shown_problems_;
}

QVariantMap AdminSection::fieldProblems() const
{
    return field_problems_;
}

SettingsFile AdminSection::file() const noexcept
{
    return file_;
}

void AdminSection::apply()
{
    host_.touch();
    if (not changed())
    {
        return;
    }
    if (auto stopping = blockers(); not stopping.empty())
    {
        LOG_TRACE_L1(
            logger_admin(), "{} is not saved, {} problems stand in the way", label_.toStdString(), stopping.size());
        setProblems(std::move(stopping));
        return;
    }
    LOG_TRACE_L1(logger_admin(),
                 "Saving {} with the changed fields {}",
                 label_.toStdString(),
                 changedFields().join(u", ").toStdString());
    save(host_.saved());
}

void AdminSection::discard()
{
    host_.touch();
    // The running change ends by reading what is saved, and that would undo the discard's own reading.
    if (busy())
    {
        return;
    }
    LOG_TRACE_L1(logger_admin(), "Discarding the edits of {}", label_.toStdString());
    revert(host_.saved());
    setProblems({});
    Q_EMIT reloaded();
    host_.reloadFileProblems();
}

void AdminSection::saveFinished(std::vector<SettingsProblem> problems, bool saved)
{
    LOG_TRACE_L1(logger_admin(),
                 "The save of {} ended, saved {}, with {} problems, changed fields {}",
                 label_.toStdString(),
                 saved,
                 problems.size(),
                 changedFields().join(u", ").toStdString());
    setProblems(std::move(problems));
    // A refused save keeps the draft, so the admin can fix it next to its problems.
    if (saved)
    {
        load(host_.saved());
        Q_EMIT reloaded();
    }
}

void AdminSection::saveRefused(const SettingsProblem &note)
{
    LOG_TRACE_L1(logger_admin(), "{} could not start its save: {}", label_.toStdString(), note.message);
    if (std::ranges::contains(problems_, note))
    {
        return;
    }
    auto shown = problems_;
    shown.push_back(note);
    setProblems(std::move(shown));
}

bool AdminSection::saving() const noexcept
{
    return saving_;
}

void AdminSection::setSaving(bool saving)
{
    if (std::exchange(saving_, saving) != saving)
    {
        Q_EMIT savingChanged();
    }
}

void AdminSection::forgetProblemsWhere(const std::function<bool(const SettingsProblem &)> &wrong)
{
    auto kept = problems_;
    if (std::erase_if(kept, wrong) > 0)
    {
        setProblems(std::move(kept));
    }
}

void AdminSection::revert(const SettingsSnapshot &saved)
{
    load(saved);
}

std::vector<SettingsProblem> AdminSection::blockers() const
{
    return {};
}

bool AdminSection::savesAtOnce() const
{
    return false;
}

void AdminSection::draftChanged()
{
    Q_EMIT changedChanged();
}

void AdminSection::setLabel(QString label)
{
    if (std::exchange(label_, label) != label)
    {
        Q_EMIT labelChanged();
    }
}

SectionHost &AdminSection::host() noexcept
{
    return host_;
}

void AdminSection::setProblems(std::vector<SettingsProblem> problems)
{
    if (problems == problems_)
    {
        return;
    }
    problems_ = std::move(problems);
    auto maps = problemMaps(problems_);
    shown_problems_ = std::move(maps.shown);
    field_problems_ = std::move(maps.by_field);
    Q_EMIT problemsChanged();
}
} // namespace Pbox::Ui
