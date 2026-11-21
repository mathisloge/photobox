// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <optional>
#include <vector>
#include <Pbox/Settings/Settings.hpp>
#include <Pbox/Settings/Validation.hpp>
#include "AdminSection.hpp"

namespace Pbox::Ui
{
class AdminEventModel;

/// One page's part of the event's own fields.
struct EventPart
{
    /// Whether saving it waits for the guests, because a saved event rebuilds what the guests see.
    bool waits_for_guests{true};
    /// Copies the part from the draft into a copy of the saved event.
    void (*copy)(const EventSettings &draft, EventSettings &into){nullptr};
    /// The part's fields that differ, named as problems name them. It may ask the model, such as for a typed date.
    QStringList (*differences)(const EventSettings &saved, const AdminEventModel &draft){nullptr};
    /// Brings back the saved values of this part and leaves the rest of the draft alone.
    void (AdminEventModel::*reset)(const EventSettings &saved){nullptr};
    /// What stops a save before it starts, or null for nothing.
    std::optional<SettingsProblem> (*blocker)(const AdminEventModel &draft){nullptr};
};

/**
 * A section over one part of the event's own fields, such as the timings.
 *
 * Its save puts only its part into the saved event, so the sessions, the
 * camera values and every other part stay as saved, also those edited on
 * other pages.
 */
class EventPartSection : public AdminSection
{
    Q_OBJECT

  public:
    /**
     * @param label The page's title.
     * @param part What belongs to the part and how it is copied, compared, reset and blocked.
     * @param draft The event's draft, which holds the part's edits.
     * @param host The menu that runs the saves.
     * @param parent The usual QObject parent.
     */
    EventPartSection(
        QString label, EventPart part, AdminEventModel &draft, SectionHost &host, QObject *parent = nullptr);

  protected:
    QStringList differences(const SettingsSnapshot &saved) const override;
    void save(const SettingsSnapshot &saved) override;
    void load(const SettingsSnapshot &saved) override;
    std::vector<SettingsProblem> blockers() const override;

  private:
    EventPart part_;
    AdminEventModel &draft_;
};
} // namespace Pbox::Ui
