// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/CameraSection.hpp"
#include <set>
#include <string>
#include <utility>
#include <Pbox/Logging/Logger.hpp>
#include "Pbox/Ui/AdminEventModel.hpp"
#include "Pbox/Ui/CameraPageModel.hpp"

DEFINE_LOGGER(admin);

namespace Pbox::Ui
{
CameraSection::CameraSection(CameraPageModel &camera, AdminEventModel &draft, SectionHost &host, QObject *parent)
    : AdminSection{tr("Kamera"), SettingsFile::Event, false, host, parent}
    , camera_{camera}
    , draft_{draft}
{
    connect(&camera_, &CameraPageModel::applied, this, &CameraSection::take);
    // A value on its way counts as changed, so its start and its end change what differs.
    connect(&camera_, &CameraPageModel::writingChanged, this, &CameraSection::draftChanged);
}

QStringList CameraSection::differences(const SettingsSnapshot &saved) const
{
    const auto &edited = draft_.draft().camera;
    const auto &kept = saved.event.camera;
    std::set<std::string> ids;
    for (const auto &[id, value] : edited)
    {
        const auto old = kept.find(id);
        if (old == kept.end() or old->second != value)
        {
            ids.insert(id);
        }
    }
    for (const auto &[id, value] : kept)
    {
        if (not edited.contains(id))
        {
            ids.insert(id);
        }
    }
    // It lands in the draft once the camera answers, and leaving before that would lose it.
    if (const auto pending = camera_.pendingSetting(); not pending.isEmpty())
    {
        ids.insert(pending.toStdString());
    }
    QStringList fields;
    for (const auto &id : ids)
    {
        fields.append(QStringLiteral("camera.%1").arg(QString::fromStdString(id)));
    }
    return fields;
}

void CameraSection::save(const SettingsSnapshot &saved)
{
    auto event = saved.event;
    event.camera = draft_.draft().camera;
    LOG_TRACE_L1(logger_admin(), "Kamera hands {} camera values to the menu", event.camera.size());
    host().saveEvent(*this, std::move(event));
}

void CameraSection::load(const SettingsSnapshot &saved)
{
    LOG_TRACE_L1(logger_admin(), "Kamera reads {} saved camera values", saved.event.camera.size());
    // The camera has these values already, so a later discard leaves them there.
    camera_.forgetChanges();
    draft_.setCameraValues(saved.event.camera);
    draftChanged();
}

void CameraSection::revert(const SettingsSnapshot &saved)
{
    LOG_TRACE_L1(logger_admin(), "Kamera gives the camera its {} saved values back", saved.event.camera.size());
    // The camera took the values at once, so it needs them back as well.
    camera_.restore(saved.event.camera);
    draft_.setCameraValues(saved.event.camera);
    draftChanged();
}

void CameraSection::take(const QString &id, const QString &value)
{
    LOG_TRACE_L1(
        logger_admin(), "The camera took {} for {}, so it joins the draft", value.toStdString(), id.toStdString());
    host().touch();
    draft_.setCameraValue(id.toStdString(), value.toStdString());
    draftChanged();
}
} // namespace Pbox::Ui
