// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/EventPartSection.hpp"
#include <utility>
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Ui/AdminEventModel.hpp"

DEFINE_LOGGER(admin);

namespace Pbox::Ui
{
EventPartSection::EventPartSection(
    QString label, EventPart part, AdminEventModel &draft, SectionHost &host, QObject *parent)
    : AdminSection{std::move(label), SettingsFile::Event, part.waits_for_guests, host, parent}
    , part_{part}
    , draft_{draft}
{
    connect(&draft_, &AdminEventModel::changed, this, &EventPartSection::draftChanged);
    // A date that starts or stops parsing changes what differs, even when the shown text stays.
    connect(&draft_, &AdminEventModel::dateProblemChanged, this, &EventPartSection::draftChanged);
}

QStringList EventPartSection::differences(const SettingsSnapshot &saved) const
{
    return part_.differences(saved.event, draft_);
}

void EventPartSection::save(const SettingsSnapshot &saved)
{
    auto event = saved.event;
    part_.copy(draft_.draft(), event);
    LOG_TRACE_L1(logger_admin(), "{} hands its part of the event to the menu", label().toStdString());
    host().saveEvent(*this, std::move(event));
}

void EventPartSection::load(const SettingsSnapshot &saved)
{
    (draft_.*part_.reset)(saved.event);
}

std::vector<SettingsProblem> EventPartSection::blockers() const
{
    if (part_.blocker == nullptr)
    {
        return {};
    }
    if (auto problem = part_.blocker(draft_); problem.has_value())
    {
        return {std::move(*problem)};
    }
    return {};
}
} // namespace Pbox::Ui
