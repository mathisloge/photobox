// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QVariantList>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/CameraSettings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include <exec/async_scope.hpp>
#include "GuiDispatcher.hpp"

namespace Pbox::Ui
{
/**
 * What the admin's camera page shows and changes.
 *
 * A value goes to the camera at once, so the live view shows what it does.
 * It only joins the event once applied(), and restore() takes it back. The
 * camera's own thread does the work and the answers come back here. Lives on
 * the GUI thread. The camera must end its work before this is destroyed.
 */
class CameraPageModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminViewModel")
    /// Each a map of id, label, kind (0 choice, 1 toggle, 2 range, 3 text, 4 action), value, choices and readOnly.
    Q_PROPERTY(QVariantList settings READ settings NOTIFY settingsChanged FINAL)
    /// Whether the camera answered the last question about its settings.
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged FINAL)
    /// What went wrong, or empty.
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged FINAL)

  public:
    /// @param camera The camera's settings, or null for a camera that has none to set.
    explicit CameraPageModel(CameraSettings *camera, QObject *parent = nullptr);
    CameraPageModel(const CameraPageModel &) = delete;
    CameraPageModel &operator=(const CameraPageModel &) = delete;
    CameraPageModel(CameraPageModel &&) = delete;
    CameraPageModel &operator=(CameraPageModel &&) = delete;
    ~CameraPageModel() override;

    QVariantList settings() const;
    bool connected() const;
    QString problem() const;

    /// Asks the camera for its settings again, such as when the page shows.
    Q_INVOKABLE void refresh();
    /// Gives the camera a value. Says applied() once it took it.
    Q_INVOKABLE void apply(const QString &id, const QString &value);
    /// Lets the camera focus once, so the admin can check it in the live view.
    Q_INVOKABLE void focusNow();

    /**
     * Takes back every value given since the last forgetChanges().
     *
     * Each goes back to the saved one, or to what the camera had before when
     * the event saves none.
     */
    void restore(const std::map<std::string, std::string> &saved);
    /// The values given so far are the event's now, so restore() leaves them alone.
    void forgetChanges();
    /// A locked menu changes nothing on the camera, even from a page that was left open.
    void setLocked(bool locked);

  Q_SIGNALS:
    void settingsChanged();
    void stateChanged();
    /// The camera took this value, so it belongs into the event's draft.
    void applied(const QString &id, const QString &value);

  private:
    void setSettings(std::vector<CameraSetting> settings);
    void setActionProblem(QString problem);
    void applyNext(std::vector<std::pair<std::string, std::string>> rest, bool failed);

    CameraSettings *camera_;
    GuiDispatcher dispatcher_;
    QVariantList setting_list_;
    std::vector<CameraSetting> settings_;
    // What the camera had before each value the admin gave.
    std::map<std::string, std::string> before_;
    bool connected_{false};
    bool locked_{false};
    // One question at a time, so an older answer never overwrites a newer one.
    bool reading_{false};
    bool read_again_{false};
    // The controls moved on their own, and an answer that changes nothing would leave them there.
    bool rows_outdated_{false};
    // Kept apart, so a good answer about the settings does not hide that a value was refused.
    QString read_problem_;
    QString action_problem_;
    // Last, so its work is joined before anything it touches goes.
    exec::async_scope scope_;
};
} // namespace Pbox::Ui
