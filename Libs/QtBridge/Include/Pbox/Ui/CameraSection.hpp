// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include "AdminSection.hpp"

namespace Pbox::Ui
{
class AdminEventModel;
class CameraPageModel;

/**
 * What the Kamera page saves and discards: the event's camera values.
 *
 * A value reaches the camera at once, so the live view shows it, and joins
 * the draft once the camera took it. A value still on its way counts as
 * changed already, so leaving the page asks first. The save puts only the
 * camera values into the saved event and does not wait for the guests. The
 * discard gives the camera the saved values back. Lives on the GUI thread.
 */
class CameraSection : public AdminSection
{
    Q_OBJECT

  public:
    /**
     * Only connects to the camera page's signals. The host may still be under construction.
     *
     * @param camera The camera page, which gives the values to the camera.
     * @param draft The event's draft, which holds the camera values.
     * @param host The menu that runs the saves.
     * @param parent The usual QObject parent.
     */
    CameraSection(CameraPageModel &camera, AdminEventModel &draft, SectionHost &host, QObject *parent = nullptr);
    CameraSection(const CameraSection &) = delete;
    CameraSection &operator=(const CameraSection &) = delete;
    CameraSection(CameraSection &&) = delete;
    CameraSection &operator=(CameraSection &&) = delete;
    ~CameraSection() override = default;

  protected:
    QStringList differences(const SettingsSnapshot &saved) const override;
    void save(const SettingsSnapshot &saved) override;
    void load(const SettingsSnapshot &saved) override;
    void revert(const SettingsSnapshot &saved) override;

  private:
    /// The camera took a value, so it belongs into the draft.
    void take(const QString &id, const QString &value);

    CameraPageModel &camera_;
    AdminEventModel &draft_;
};
} // namespace Pbox::Ui
