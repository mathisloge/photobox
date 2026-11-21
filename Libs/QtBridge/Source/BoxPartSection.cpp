// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/BoxPartSection.hpp"
#include <utility>
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Ui/AdminBoxModel.hpp"

DEFINE_LOGGER(admin);

namespace Pbox::Ui
{
BoxPartSection::BoxPartSection(QString label, BoxPart part, AdminBoxModel &draft, SectionHost &host, QObject *parent)
    : AdminSection{std::move(label), SettingsFile::Box, part.waits_for_guests, host, parent}
    , part_{part}
    , draft_{draft}
{
    connect(&draft_, &AdminBoxModel::draftChanged, this, &BoxPartSection::draftChanged);
}

QStringList BoxPartSection::differences(const SettingsSnapshot &saved) const
{
    return part_.differences(saved.box, draft_.draft());
}

void BoxPartSection::save(const SettingsSnapshot &saved)
{
    auto box = saved.box;
    part_.copy(draft_.draft(), box);
    LOG_TRACE_L1(logger_admin(), "{} hands its part of box.json to the menu", label().toStdString());
    host().saveBox(*this, std::move(box));
}

void BoxPartSection::load(const SettingsSnapshot &saved)
{
    (draft_.*part_.reset)(saved.box);
}
} // namespace Pbox::Ui
