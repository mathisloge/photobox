// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <cstdint>
#include <functional>
#include <vector>
#include <Pbox/Box/BoxController.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/// Which file a section writes.
enum class SettingsFile : std::uint8_t
{
    Box,
    Event,
};

class AdminSection;

/**
 * What a section needs from the menu. AdminViewModel is the one host. Lives on the GUI thread.
 *
 * A host runs one change at a time. It hands a section's save to the
 * controller and answers it with AdminSection::saveFinished().
 */
class SectionHost : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS

  public:
    using QObject::QObject;
    SectionHost(const SectionHost &) = delete;
    SectionHost &operator=(const SectionHost &) = delete;
    SectionHost(SectionHost &&) = delete;
    SectionHost &operator=(SectionHost &&) = delete;
    ~SectionHost() override = default;

    /// The settings as last saved.
    virtual const SettingsSnapshot &saved() const = 0;
    /// True while a change runs or a value is on its way to the camera.
    virtual bool busy() const = 0;
    /// Whether the admin ticked replacing this file and it is broken.
    virtual bool replaces(SettingsFile file) const = 0;
    /// Saves box.json as the section's one change, unless another change runs. The section hears saveFinished().
    virtual void saveBox(AdminSection &section, BoxSettings box) = 0;
    /// Saves the event as the section's one change, unless another change runs. The section hears saveFinished().
    virtual void saveEvent(AdminSection &section, EventSettings event) = 0;
    /// Reads the files' own problems again, because a discard brings back rows whose problems were forgotten.
    virtual void reloadFileProblems() = 0;
    /// Keeps the menu open, as any touch does.
    virtual void touch() = 0;

  Q_SIGNALS:
    /// The saved settings changed, so every section compares its draft again.
    void settingsChanged();
    void busyChanged();
    /// The tick to replace a broken file changed, so every section of that file is savable or not.
    void replaceBrokenChanged();
};

/**
 * One page's part of the settings, which the page saves and discards on its own.
 *
 * A section compares its draft with what is saved, so `changed` and
 * `changedFields` are computed when read. Its save puts only its own part
 * into a copy of the saved file, so an unsaved edit on another page stays a
 * draft. Each section writes only box.json or only the event. Lives on the
 * GUI thread.
 */
class AdminSection : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the admin's models")
    /// A short name for the save bar and the leave dialog, such as "Drucker".
    Q_PROPERTY(QString label READ label NOTIFY labelChanged FINAL)
    /// True while the part differs from what is saved, or while its broken file may be replaced.
    Q_PROPERTY(bool changed READ changed NOTIFY changedChanged FINAL)
    /// The changed fields, named as problems name them, so the page marks them.
    Q_PROPERTY(QStringList changedFields READ changedFields NOTIFY changedChanged FINAL)
    /// True while the menu runs a change, so nothing can be saved or discarded now.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)
    /// True while this section's own save runs, so only its bar says that the save waits for the guests.
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged FINAL)
    /// Whether a save waits for the guests to finish, because it rebuilds the devices.
    Q_PROPERTY(bool waitsForGuests READ waitsForGuests CONSTANT FINAL)
    /// The last save's problems, each a map of file, line, field and message.
    Q_PROPERTY(QVariantList problems READ problems NOTIFY problemsChanged FINAL)
    /// The first of the last save's messages for each field.
    Q_PROPERTY(QVariantMap fieldProblems READ fieldProblems NOTIFY problemsChanged FINAL)

  public:
    /**
     * Only connects signals. The host may still be under construction, so none of its functions is called here.
     *
     * @param label The page's title, shown in the save bar and the leave dialog.
     * @param file The one file this section writes.
     * @param waits_for_guests Whether its save waits for the guests to finish.
     * @param host The menu that runs the saves.
     * @param parent The usual QObject parent.
     */
    AdminSection(QString label, SettingsFile file, bool waits_for_guests, SectionHost &host, QObject *parent = nullptr);
    AdminSection(const AdminSection &) = delete;
    AdminSection &operator=(const AdminSection &) = delete;
    AdminSection(AdminSection &&) = delete;
    AdminSection &operator=(AdminSection &&) = delete;
    ~AdminSection() override = default;

    QString label() const;
    bool changed() const;
    QStringList changedFields() const;
    bool busy() const;
    bool waitsForGuests() const noexcept;
    QVariantList problems() const;
    QVariantMap fieldProblems() const;
    SettingsFile file() const noexcept;

    /// Saves the part, unless a blocker stands. Nothing happens while it is unchanged.
    Q_INVOKABLE void apply();
    /// Takes back what was edited and the last save's problems. Does nothing while busy.
    Q_INVOKABLE void discard();
    /// The host's answer to this section's save. A save that changed the file reads the part again.
    void saveFinished(std::vector<SettingsProblem> problems, bool saved);
    /**
     * The host could not start the save, such as while another change runs.
     *
     * The note joins the problems shown, so what the last save refused stays next to its fields.
     */
    void saveRefused(const SettingsProblem &note);
    /// True while this section's own save runs. The host sets it around the save.
    bool saving() const noexcept;
    void setSaving(bool saving);
    /// Problems point at rows by their place, so a change to the rows makes them wrong.
    void forgetProblemsWhere(const std::function<bool(const SettingsProblem &)> &wrong);

  Q_SIGNALS:
    void labelChanged();
    void changedChanged();
    void busyChanged();
    void savingChanged();
    void problemsChanged();
    /// The draft was read again from what is saved, after a save that changed the file or a discard.
    void reloaded();

  protected:
    /// The part's fields that differ from saved. Empty when nothing changed.
    virtual QStringList differences(const SettingsSnapshot &saved) const = 0;
    /// Puts the part into a copy of the saved file and hands it to the host.
    virtual void save(const SettingsSnapshot &saved) = 0;
    /// Reads the part from what was saved.
    virtual void load(const SettingsSnapshot &saved) = 0;
    /// Takes back what was edited. The default is load().
    virtual void revert(const SettingsSnapshot &saved);
    /// Problems that stop a save before it starts. None by default.
    virtual std::vector<SettingsProblem> blockers() const;
    /**
     * Whether every change of the part is saved the moment it is made. False by default.
     *
     * Such a part has no save bar to save the tick to replace a broken file
     * with, so the tick alone does not make it changed.
     */
    virtual bool savesAtOnce() const;
    /// The draft changed, so changed and changedFields are read again.
    void draftChanged();
    void setLabel(QString label);
    SectionHost &host() noexcept;

  private:
    void setProblems(std::vector<SettingsProblem> problems);

    QString label_;
    SettingsFile file_;
    bool waits_for_guests_;
    SectionHost &host_;
    std::vector<SettingsProblem> problems_;
    // Built once per change, because every field of the page reads them.
    QVariantList shown_problems_;
    QVariantMap field_problems_;
    bool saving_{false};
};
} // namespace Pbox::Ui
