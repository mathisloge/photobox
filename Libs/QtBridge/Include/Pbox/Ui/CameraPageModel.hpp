// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QVariantList>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/CameraSettings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include "AdminSection.hpp"
#include "CameraSection.hpp"
#include "GuiTasks.hpp"

namespace Pbox::Ui
{
class AdminEventModel;

/**
 * What the admin's camera page shows and changes.
 *
 * A value goes to the camera at once, so the live view shows what it does.
 * It only joins the event's draft once applied(), and restore() takes it
 * back. Its section saves the values with the event. While writing() is true,
 * an answer is still to come that changes the draft. The camera's own thread
 * does the work and the answers come back here. Lives on the GUI thread. The
 * camera must end its work before this is destroyed.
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
    /// Whether the camera cannot keep photos on its card, so the admin's wish to keep them is not met.
    Q_PROPERTY(bool keepingFails READ keepingFails NOTIFY stateChanged FINAL)
    /// What went wrong, or empty.
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged FINAL)
    /// What the Kamera page saves and discards: the event's camera values.
    Q_PROPERTY(Pbox::Ui::AdminSection *section READ section CONSTANT FINAL)

  public:
    /**
     * @param camera The camera's settings, or null for a camera that has none to set.
     * @param draft The event's draft, which the section keeps the taken values in.
     * @param host The menu that saves the section. It may still be under construction.
     * @param parent The QObject that owns this model.
     */
    CameraPageModel(CameraSettings *camera, AdminEventModel &draft, SectionHost &host, QObject *parent = nullptr);
    CameraPageModel(const CameraPageModel &) = delete;
    CameraPageModel &operator=(const CameraPageModel &) = delete;
    CameraPageModel(CameraPageModel &&) = delete;
    CameraPageModel &operator=(CameraPageModel &&) = delete;

    QVariantList settings() const;
    bool connected() const;
    bool keepingFails() const;
    QString problem() const;
    /// Whether a value is on its way to the camera. Nothing else may change the draft until it has answered.
    bool writing() const;
    /// The id of the value the admin gave that the camera has not answered yet, or empty. Values going back name none.
    QString pendingSetting() const;
    AdminSection *section();

    /// Asks the camera for its settings again, such as when the page shows. What went wrong before is forgotten.
    Q_INVOKABLE void refresh();
    /// Gives the camera a value. Says applied() once it took it. While held or writing it does nothing.
    Q_INVOKABLE void apply(const QString &id, const QString &value);
    /// Lets the camera focus once, so the admin can check it in the live view. While held it does nothing.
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
    /// A locked menu or a running change allows no new value, even from a page that was left open.
    void setHeld(bool held);

  Q_SIGNALS:
    void settingsChanged();
    void stateChanged();
    void writingChanged();
    /// The camera took this value, so it belongs into the event's draft.
    void applied(const QString &id, const QString &value);

  private:
    void readSettings();
    void setSettings(std::vector<CameraSetting> settings);
    void setActionProblem(QString problem);
    /**
     * Reads the camera's settings and shows them, or that no camera answers.
     *
     * A refresh asked for while it waits makes it read once more. A read that began while it showed its answer takes
     * that repeat over instead.
     */
    GuiTask<void> readCamera();
    /// Gives the camera one value and says applied() once it took it, unless restore() took the value back meanwhile.
    GuiTask<void> writeValue(QString id, QString value, std::uint64_t restores);
    /// Lets the camera focus once, and shows a problem if it cannot.
    GuiTask<void> focus();
    /// Gives the camera its earlier values back, one after the other. One it refuses does not stop the others.
    GuiTask<void> restoreValues(std::vector<std::pair<std::string, std::string>> back);
    void beginWrite();
    void endWrite();

    CameraSettings *camera_;
    QVariantList setting_list_;
    std::vector<CameraSetting> settings_;
    // What the camera had before each value the admin gave.
    std::map<std::string, std::string> before_;
    bool connected_{false};
    bool keeping_fails_{false};
    bool held_{false};
    int writes_{0};
    // Counted by restore(), so a value it took back does not join the draft when its answer comes later.
    std::uint64_t restores_{0};
    // One question at a time, so an older answer never overwrites a newer one.
    bool reading_{false};
    bool read_again_{false};
    // The controls moved on their own, and an answer that changes nothing would leave them there.
    bool rows_outdated_{false};
    // Kept apart, so a good answer about the settings does not hide that a value was refused.
    QString read_problem_;
    QString action_problem_;
    // The id of the value on its way, until the camera answered.
    QString pending_setting_;
    // After what it reads.
    CameraSection section_;
    // Last, so its flows end before anything they touch goes.
    GuiTasks tasks_;
};
} // namespace Pbox::Ui
