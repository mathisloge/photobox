// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <Pbox/Settings/Settings.hpp>
#include "AdminSection.hpp"

namespace Pbox::Ui
{
class AdminBoxModel;

/// One page's part of box.json.
struct BoxPart
{
    /// Whether saving it waits for the guests, because it rebuilds the devices.
    bool waits_for_guests{true};
    /// Copies the part from the draft into a copy of the saved box.
    void (*copy)(const BoxSettings &draft, BoxSettings &into){nullptr};
    /// The part's fields that differ, named as the page's FieldProblems name them.
    QStringList (*differences)(const BoxSettings &saved, const BoxSettings &draft){nullptr};
    /// Brings back the saved values of this part and leaves the rest of the draft alone.
    void (AdminBoxModel::*reset)(const BoxSettings &saved){nullptr};
};

/**
 * A section over one part of the box layer's draft, such as the printer.
 *
 * Its save puts only its part into the saved box.json, so the PIN and every
 * other part stay as saved, also those edited on other pages.
 */
class BoxPartSection : public AdminSection
{
    Q_OBJECT

  public:
    /**
     * @param label The page's title.
     * @param part What belongs to the part and how it is copied, compared and reset.
     * @param draft The box layer's draft, which holds the part's edits.
     * @param host The menu that runs the saves.
     * @param parent The usual QObject parent.
     */
    BoxPartSection(QString label, BoxPart part, AdminBoxModel &draft, SectionHost &host, QObject *parent = nullptr);

  protected:
    QStringList differences(const SettingsSnapshot &saved) const override;
    void save(const SettingsSnapshot &saved) override;
    void load(const SettingsSnapshot &saved) override;

  private:
    BoxPart part_;
    AdminBoxModel &draft_;
};
} // namespace Pbox::Ui
