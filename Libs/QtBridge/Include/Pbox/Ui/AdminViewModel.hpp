// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>
#include <Pbox/Box/BoxController.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include <exec/async_scope.hpp>
#include "AdminBoxModel.hpp"
#include "AdminSessionModel.hpp"
#include "CameraPageModel.hpp"
#include "CollagePreviewProvider.hpp"
#include "DeviceStatusModel.hpp"
#include "GuiDispatcher.hpp"

namespace Pbox::Ui
{
/**
 * The admin menu's side of the settings.
 *
 * It edits copies and hands them to the controller, which saves and applies
 * them. Results come back on the GUI thread. Shut the controller down before
 * destroying this view model, because changes still waiting complete then.
 *
 * QML passes a broken file's fate as a bool and a file's place as a number,
 * because the admin's pages do not import this module, so their tests can
 * pass a stub. Each becomes its enum, BrokenFile or ImportPlace, right here.
 */
class AdminViewModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by Backend")
    Q_PROPERTY(bool unlocked READ unlocked NOTIFY unlockedChanged FINAL)
    /// False while box.json has no PIN, so the admin asks for one.
    Q_PROPERTY(bool pinSet READ pinSet NOTIFY settingsChanged FINAL)
    /// How long the PIN pad stays locked after too many wrong PINs.
    Q_PROPERTY(int lockedSeconds READ lockedSeconds NOTIFY lockedSecondsChanged FINAL)
    /// True while a change is being applied.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)
    /// True while a change waits for the guests to finish, and while the devices are set up again after that.
    Q_PROPERTY(bool waitingForGuests READ waitingForGuests NOTIFY waitingForGuestsChanged FINAL)
    /// True while box.json could not be read and is kept until the admin replaces it.
    Q_PROPERTY(bool boxBroken READ boxBroken NOTIFY settingsChanged FINAL)
    /// True while the current event's file could not be read and is kept until the admin replaces it.
    Q_PROPERTY(bool eventBroken READ eventBroken NOTIFY settingsChanged FINAL)
    /// True while box.json gives no PIN the pad can type. The menu stays shut until it is fixed by hand.
    Q_PROPERTY(bool repairNeeded READ repairNeeded NOTIFY settingsChanged FINAL)
    Q_PROPERTY(QString eventName READ eventName WRITE setEventName NOTIFY draftChanged FINAL)
    /// Written "2026-11-14", or empty for no date.
    Q_PROPERTY(QString eventDate READ eventDate WRITE setEventDate NOTIFY draftChanged FINAL)
    Q_PROPERTY(int countdown READ countdown WRITE setCountdown NOTIFY draftChanged FINAL)
    Q_PROPERTY(int previewDuration READ previewDuration WRITE setPreviewDuration NOTIFY draftChanged FINAL)
    Q_PROPERTY(int printConfirmDelay READ printConfirmDelay WRITE setPrintConfirmDelay NOTIFY draftChanged FINAL)
    Q_PROPERTY(Pbox::Ui::AdminSessionModel *sessions READ sessions CONSTANT FINAL)
    /// The session the last collage answer is about, by id, and that answer: a preview's address or a problem.
    Q_PROPERTY(QString collageSession READ collageSession NOTIFY collageChanged FINAL)
    Q_PROPERTY(QString collagePreview READ collagePreview NOTIFY collageChanged FINAL)
    Q_PROPERTY(QString collageProblem READ collageProblem NOTIFY collageChanged FINAL)
    /// While a preview is made. One at a time, because each renders the whole collage.
    Q_PROPERTY(bool previewingCollage READ previewingCollage NOTIFY collageChanged FINAL)
    /// What the camera page shows and changes.
    Q_PROPERTY(Pbox::Ui::CameraPageModel *camera READ camera CONSTANT FINAL)
    /// The box layer's draft, which the device pages edit.
    Q_PROPERTY(Pbox::Ui::AdminBoxModel *box READ box CONSTANT FINAL)
    /// Each a map of id, name and date.
    Q_PROPERTY(QVariantList events READ events NOTIFY settingsChanged FINAL)
    Q_PROPERTY(QString currentEvent READ currentEvent NOTIFY settingsChanged FINAL)
    Q_PROPERTY(Pbox::Ui::DeviceStatusModel *status READ status CONSTANT FINAL)
    Q_PROPERTY(QStringList logLines READ logLines NOTIFY logLinesChanged FINAL)
    /**
     * Each a map of file, line (0 when unknown), field and message.
     *
     * A date that does not parse comes first, then the saved files' own
     * mistakes, then the last change's. Each field's first one is what
     * problemFor() returns.
     */
    Q_PROPERTY(QVariantList problems READ problems NOTIFY problemsChanged FINAL)
    /// The first problem's message for each field, so a page looks its fields up instead of searching.
    Q_PROPERTY(QVariantMap fieldProblems READ fieldProblems NOTIFY problemsChanged FINAL)
    /// Where the file dialog opens, the folder the system mounts USB sticks in.
    Q_PROPERTY(QUrl stickFolder READ stickFolder CONSTANT FINAL)
    /// While a picked file is being copied. One copy runs at a time, so its answer is never mistaken for another's.
    Q_PROPERTY(bool importing READ importing NOTIFY importingChanged FINAL)

  public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;

    /**
     * @param controller The box this menu changes.
     * @param clock The time the PIN lock counts against. Tests pass their own.
     * @param idle_timeout How long the menu stays open without a touch before it locks again.
     * @param parent The usual QObject parent.
     */
    explicit AdminViewModel(
        BoxController &controller,
        Clock clock = [] { return std::chrono::steady_clock::now(); },
        std::chrono::milliseconds idle_timeout = std::chrono::minutes{5},
        QObject *parent = nullptr);
    AdminViewModel(const AdminViewModel &) = delete;
    AdminViewModel &operator=(const AdminViewModel &) = delete;
    AdminViewModel(AdminViewModel &&) = delete;
    AdminViewModel &operator=(AdminViewModel &&) = delete;
    ~AdminViewModel() override;

    bool unlocked() const;
    bool pinSet() const;
    int lockedSeconds() const;
    bool busy() const;
    bool waitingForGuests() const;
    bool boxBroken() const;
    bool eventBroken() const;
    bool repairNeeded() const;
    QString eventName() const;
    void setEventName(const QString &name);
    QString eventDate() const;
    void setEventDate(const QString &date);
    int countdown() const;
    void setCountdown(int seconds);
    int previewDuration() const;
    void setPreviewDuration(int seconds);
    int printConfirmDelay() const;
    void setPrintConfirmDelay(int seconds);
    AdminSessionModel *sessions();
    AdminBoxModel *box();
    QVariantList events() const;
    QString currentEvent() const;
    DeviceStatusModel *status();
    QString collageSession() const;
    QString collagePreview() const;
    QString collageProblem() const;
    bool previewingCollage() const;
    /// Where previews go for QML to show. The engine owns it, and without it nothing is shown.
    void setCollagePreviews(CollagePreviewProvider *previews);
    /// Makes the session a collage with this template, and chooses all its slots once they are read.
    Q_INVOKABLE void useTemplate(int row, const QString &relative_path);
    /// Reads the slots of the session's template, for the admin to choose from. The chosen ones stay.
    Q_INVOKABLE void readTemplateSlots(int row);
    /// Makes a preview of the session's collage as it is edited.
    Q_INVOKABLE void previewSession(int row);
    CameraPageModel *camera();
    /// A value the camera took joins the event's draft, so the next apply keeps it.
    void setCameraValue(const QString &id, const QString &value);
    QStringList logLines() const;
    QVariantList problems() const;
    QVariantMap fieldProblems() const;
    QUrl stickFolder() const;
    bool importing() const;

    /**
     * Opens the admin for the right PIN. Five wrong ones lock the pad for 30 s. The PIN is never logged.
     *
     * A broken box.json still asks for the PIN it holds. When it gives no PIN the pad can type, no PIN opens it.
     */
    Q_INVOKABLE bool unlock(const QString &pin);
    Q_INVOKABLE void lock();
    /**
     * Saves and applies what was edited: the box layer first, then the event.
     *
     * A box change that comes back with problems stops there, so the event is
     * not applied on top of a box that was refused. A broken file is only
     * replaced when the admin said so.
     */
    Q_INVOKABLE void apply(bool replace_broken = false);
    /// Brings back the saved values.
    Q_INVOKABLE void discard();
    Q_INVOKABLE void switchEvent(const QString &id, bool replace_broken);
    Q_INVOKABLE void createEvent(const QString &name, const QString &date, bool replace_broken);
    Q_INVOKABLE void setPin(const QString &pin, bool replace_broken);
    /**
     * Copies a file picked in Qt's file dialog to its place, so the settings that name it stay self-contained.
     *
     * @param place 0 for a collage template into the event, 1 for a certificate into the box's data folder.
     * Says imported() or importFailed() once done. A locked menu copies nothing.
     */
    Q_INVOKABLE void importFile(const QUrl &file, int place);
    /// Reads the log and the devices' rows again, such as the photos waiting for a storage target.
    Q_INVOKABLE void refreshLog();
    /// Any touch in the menu keeps it open. It locks after the idle timeout without one.
    Q_INVOKABLE void touch();
    /// The message for one field, such as "sessions[0].name", or empty.
    Q_INVOKABLE QString problemFor(const QString &field) const;

  Q_SIGNALS:
    void unlockedChanged();
    void lockedSecondsChanged();
    void busyChanged();
    void waitingForGuestsChanged();
    void settingsChanged();
    void draftChanged();
    void logLinesChanged();
    void problemsChanged();
    /// The copy is in place. The path is relative to the event folder for a template, or to the data folder.
    void imported(const QString &relative_path, int place);
    void importFailed(const QString &message);
    void importingChanged();
    void collageChanged();

  private:
    /// What a change replaces once it completed.
    enum class Change
    {
        /// The event the admin edited.
        Event,
        /// Only the box layer, so unsaved edits of the event stay.
        Box,
        /// Another event, so the edits of the old one go.
        OtherEvent,
        /// The box layer and then the event, both from their drafts.
        BoxThenEvent,
    };

    /// Whether a reload starts the box's draft from what was saved or keeps what the admin typed.
    enum class BoxDraft : std::uint8_t
    {
        Reset,
        Keep,
    };
    void reload(BoxDraft box_draft = BoxDraft::Reset);
    void setImporting(bool importing);
    /// Problems point at rows by their place, so a change to the rows makes them wrong.
    void forgetProblemsWhere(const std::function<bool(const SettingsProblem &)> &wrong);
    void run(Change change, ApplySender sender);
    void finished(Change change, std::vector<SettingsProblem> problems);
    void setProblems(std::vector<SettingsProblem> problems);
    std::vector<SettingsProblem> shownProblems() const;
    /// Builds what problems() and fieldProblems() return, then says they changed.
    void problemsUpdated();
    void setBusy(bool busy);
    void updateCameraHold();
    void followCamera(DeviceHealth health);
    enum class ChooseSlots : std::uint8_t
    {
        KeepChosen,
        All,
    };
    void readSlotsOf(const SessionSettings &session, ChooseSlots choose);
    void setCollageAnswer(std::string session_id, QString preview, QString problem);
    void setPaused(bool paused);

    BoxController &controller_;
    Clock clock_;
    GuiDispatcher dispatcher_;
    SettingsSnapshot saved_;
    EventSettings draft_;
    AdminSessionModel sessions_;
    AdminBoxModel box_;
    CameraPageModel camera_;
    DeviceStatusModel status_;
    QStringList log_lines_;
    // The last change's problems. The saved files' own are in saved_.
    std::vector<SettingsProblem> problems_;
    QVariantList shown_problems_;
    QVariantMap field_problems_;
    // A date that does not parse. Kept apart, so nothing is applied while it stands.
    std::optional<SettingsProblem> date_problem_ = std::nullopt;
    // What was typed into the date field while it does not parse.
    QString typed_date_;
    bool unlocked_{false};
    bool busy_{false};
    bool paused_{false};
    int wrong_pins_{0};
    std::chrono::steady_clock::time_point locked_until_{};
    bool importing_{false};
    DeviceHealth camera_health_{DeviceHealth::Connecting};
    CollagePreviewProvider *collage_previews_{nullptr};
    QString collage_session_;
    QString collage_preview_;
    QString collage_problem_;
    bool previewing_collage_{false};
    // Raised by a pick and a reload, so a preview made from what was before does not show when it comes.
    std::uint64_t collage_edits_{0};
    QTimer lock_tick_;
    QTimer idle_;
    exec::async_scope scope_;
};
} // namespace Pbox::Ui
