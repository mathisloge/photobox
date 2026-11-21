// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QPointer>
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
#include "AdminBoxModel.hpp"
#include "AdminEventModel.hpp"
#include "AdminSection.hpp"
#include "AdminSessionModel.hpp"
#include "CameraPageModel.hpp"
#include "CollageEditorModel.hpp"
#include "DeviceStatusModel.hpp"
#include "GuiDispatcher.hpp"
#include "GuiTasks.hpp"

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
 *
 * It hosts the pages' sections. It knows only the open page's section, which
 * the menu sets, and asks before the menu leaves it with unsaved edits. What a
 * section holds stays with the section.
 */
class AdminViewModel : public SectionHost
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
    /// The event's own fields as edited.
    Q_PROPERTY(Pbox::Ui::AdminEventModel *event READ eventFields CONSTANT FINAL)
    Q_PROPERTY(Pbox::Ui::AdminSessionModel *sessions READ sessions CONSTANT FINAL)
    /// What the collage editor asks of the box.
    Q_PROPERTY(Pbox::Ui::CollageEditorModel *collage READ collage CONSTANT FINAL)
    /// What the camera page shows and changes.
    Q_PROPERTY(Pbox::Ui::CameraPageModel *camera READ camera CONSTANT FINAL)
    /// The box layer's draft, which the device pages edit.
    Q_PROPERTY(Pbox::Ui::AdminBoxModel *box READ box CONSTANT FINAL)
    /// Each a map of id, name and date.
    Q_PROPERTY(QVariantList events READ events NOTIFY settingsChanged FINAL)
    Q_PROPERTY(QString currentEvent READ currentEvent NOTIFY settingsChanged FINAL)
    /// The running event's name as saved, so the top bar holds still while the name is typed.
    Q_PROPERTY(QString eventName READ eventName NOTIFY settingsChanged FINAL)
    /// The admin's tick that lets the next save replace a broken box.json or event file. The lock clears it.
    Q_PROPERTY(bool replaceBroken READ replaceBroken WRITE setReplaceBroken NOTIFY replaceBrokenChanged FINAL)
    Q_PROPERTY(Pbox::Ui::DeviceStatusModel *status READ status CONSTANT FINAL)
    /// What the guests see as warnings right now, each a map of id, text and hint (empty without one).
    Q_PROPERTY(QVariantList guestWarnings READ guestWarnings NOTIFY guestWarningsChanged FINAL)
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
    /**
     * Why the new event's date cannot be taken, or empty.
     *
     * It shows at the new event's own field, so the running event's date stays
     * clean. The next createEvent(), another current event and the lock clear it.
     */
    Q_PROPERTY(QString newEventProblem READ newEventProblem NOTIFY newEventProblemChanged FINAL)
    /// Why the new event's name was refused, or empty. It shows at the new event's own field and clears as the date's.
    Q_PROPERTY(QString newEventNameProblem READ newEventNameProblem NOTIFY newEventProblemChanged FINAL)
    /// The section of the page the menu shows, or null for a page without one, such as Status.
    Q_PROPERTY(
        Pbox::Ui::AdminSection *openSection READ openSection WRITE setOpenSection NOTIFY openSectionChanged FINAL)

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
    bool busy() const override;
    bool waitingForGuests() const;
    bool boxBroken() const;
    bool eventBroken() const;
    bool repairNeeded() const;
    /// Named apart from QObject::event().
    AdminEventModel *eventFields();
    AdminSessionModel *sessions();
    AdminBoxModel *box();
    QVariantList events() const;
    QString currentEvent() const;
    QString eventName() const;
    bool replaceBroken() const;
    void setReplaceBroken(bool replace);
    DeviceStatusModel *status();
    CollageEditorModel *collage();
    CameraPageModel *camera();
    QVariantList guestWarnings() const;
    QStringList logLines() const;
    QVariantList problems() const;
    QVariantMap fieldProblems() const;
    QUrl stickFolder() const;
    bool importing() const;
    AdminSection *openSection() const;
    void setOpenSection(AdminSection *section);
    QString newEventProblem() const;
    QString newEventNameProblem() const;

    const SettingsSnapshot &saved() const override;
    bool replaces(SettingsFile file) const override;
    void saveBox(AdminSection &section, BoxSettings box) override;
    void saveEvent(AdminSection &section, EventSettings event) override;
    void reloadFileProblems() override;

    /**
     * Opens the admin for the right PIN. Five wrong ones lock the pad for 30 s. The PIN is never logged.
     *
     * A broken box.json still asks for the PIN it holds. When it gives no PIN the pad can type, no PIN opens it.
     */
    Q_INVOKABLE bool unlock(const QString &pin);
    /// Discards the open section's edits, because nobody is there to ask, and the last change's problems.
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
    /// Creates an event and switches to it. A date that does not parse creates nothing and sets newEventProblem.
    Q_INVOKABLE void createEvent(const QString &name, const QString &date, bool replace_broken);
    Q_INVOKABLE void setPin(const QString &pin, bool replace_broken);
    /**
     * Copies a file picked in Qt's file dialog to its place, so the settings that name it stay self-contained.
     *
     * Says imported() or importFailed() once done. A locked menu copies nothing.
     *
     * @param file The picked file.
     * @param place 0 for a collage template into the event, 1 for a certificate into the box's data folder, 2 for a
     * font into the event.
     */
    Q_INVOKABLE void importFile(const QUrl &file, int place);
    /// Reads the log lines again.
    Q_INVOKABLE void refreshLog();
    /**
     * Reads the devices' rows again, such as the photos waiting for a storage target.
     *
     * Some rows change without a report, like the event folder's, so the menu reads them while it is open.
     */
    Q_INVOKABLE void refreshStatus();
    /// Any touch in the menu keeps it open. It locks after the idle timeout without one.
    Q_INVOKABLE void touch() override;
    /**
     * Whether the menu may leave the open page at once.
     *
     * True without an open section, while it is unchanged, or while its own
     * save runs. Any other running change still asks. A true answer drops a
     * leave that waits for a save.
     */
    Q_INVOKABLE bool requestLeave();
    /**
     * The admin's answer to leaving a page with unsaved edits.
     *
     * 0 keeps everything. 1 discards the open section and says leaveAllowed().
     * 2 saves it and says leaveAllowed() once the save changed the file and
     * left the section unchanged. A refused save, a busy menu or a blocker
     * drops the leave and says nothing, so the admin stays on the page.
     */
    Q_INVOKABLE void answerLeave(int answer);
    /// The message for one field, such as "sessions[0].name", or empty.
    Q_INVOKABLE QString problemFor(const QString &field) const;

  Q_SIGNALS:
    void unlockedChanged();
    void lockedSecondsChanged();
    void waitingForGuestsChanged();
    void logLinesChanged();
    void guestWarningsChanged();
    void problemsChanged();
    /// The copy is in place. The path is relative to the event folder for a template, or to the data folder.
    void imported(const QString &relative_path, int place);
    void importFailed(const QString &message);
    void importingChanged();
    void openSectionChanged();
    void newEventProblemChanged();
    /// The menu may leave the open page now. It comes after the saved state is in place.
    void leaveAllowed();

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
    void setNewEventProblem(QString problem);
    void setNewEventNameProblem(QString problem);
    /// The new event's form starts clean, such as for the next try or the next person.
    void clearNewEventProblems();
    /// Problems point at rows by their place, so a change to the rows makes them wrong.
    void forgetProblemsWhere(const std::function<bool(const SettingsProblem &)> &wrong);
    /// Starts a change once the menu is open and no other change runs, and shows what it left.
    void run(Change change, GuiTask<std::vector<SettingsProblem>> change_flow);
    /// Waits for a change and hands its problems to finished(). A failure shows as one problem.
    GuiTask<void> finish(Change change, GuiTask<std::vector<SettingsProblem>> change_flow);
    /// Starts a section's save as the one change, or answers it with the busy note.
    void runSave(AdminSection &section, GuiTask<std::vector<SettingsProblem>> change_flow);
    /// Waits for a section's save, takes what was saved, answers the section and lets a waiting leave go.
    GuiTask<void> finishSave(QPointer<AdminSection> section, GuiTask<std::vector<SettingsProblem>> change_flow);
    /// One change of the controller, as a flow.
    GuiTask<std::vector<SettingsProblem>> applied(ApplySender sender);
    /// Creating an event, as a flow. The new event's own name and date problems go to its form's fields.
    GuiTask<std::vector<SettingsProblem>> created(ApplySender sender);
    /// Saves the box and then the event, unless the box was refused or the event did not change.
    GuiTask<std::vector<SettingsProblem>> applyBoxThenEvent(BoxSettings box,
                                                            std::optional<EventSettings> event,
                                                            BrokenFile broken);
    /// Copies a picked file to its place and tells the page where it went, or why it could not be copied.
    GuiTask<void> copyFile(std::filesystem::path source, ImportPlace place, int shown_place);
    void finished(Change change, std::vector<SettingsProblem> problems);
    void setProblems(std::vector<SettingsProblem> problems);
    std::vector<SettingsProblem> shownProblems() const;
    /// Builds what problems() and fieldProblems() return, then says they changed.
    void problemsUpdated();
    void setBusy(bool busy);
    void updateCameraHold();
    void followCamera(DeviceHealth health);
    void setPaused(bool paused);
    void followWarnings(const std::vector<GuestWarning> &warnings);

    BoxController &controller_;
    Clock clock_;
    GuiDispatcher dispatcher_;
    SettingsSnapshot saved_;
    AdminEventModel event_;
    AdminSessionModel sessions_;
    AdminBoxModel box_;
    CameraPageModel camera_;
    CollageEditorModel collage_;
    DeviceStatusModel status_;
    QStringList log_lines_;
    QVariantList guest_warnings_;
    // The last change's problems. The saved files' own are in saved_.
    std::vector<SettingsProblem> problems_;
    QVariantList shown_problems_;
    QVariantMap field_problems_;
    bool unlocked_{false};
    bool busy_{false};
    bool paused_{false};
    int wrong_pins_{0};
    std::chrono::steady_clock::time_point locked_until_{};
    bool importing_{false};
    bool replace_broken_{false};
    DeviceHealth camera_health_{DeviceHealth::Connecting};
    // A page's section can go while the menu still names it, such as a session's.
    QPointer<AdminSection> open_section_;
    // The section whose running save the menu waits for before it leaves the page.
    QPointer<AdminSection> leaving_;
    QString new_event_problem_;
    QString new_event_name_problem_;
    QTimer lock_tick_;
    QTimer idle_;
    // Last, so its flows end before anything they touch goes.
    GuiTasks tasks_;
};
} // namespace Pbox::Ui
