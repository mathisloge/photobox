// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <string>
#include <Pbox/Settings/Settings.hpp>
#include "AdminSection.hpp"

namespace Pbox::Ui
{
class AdminSessionModel;

/**
 * Which of the saved sessions the event keeps, and their order. Each keeps its saved fields.
 *
 * A removal or a move is saved at once, so the list holds no edits of its
 * own. Its field is "sessions" while the members or their order differ. A
 * new session and a session's own fields belong to that session's page.
 * Lives on the GUI thread.
 */
class SessionListSection : public AdminSection
{
    Q_OBJECT

  public:
    /**
     * @param draft The sessions as edited, which outlive this section.
     * @param host The menu that runs the saves. It may still be under construction.
     * @param parent The usual QObject parent.
     */
    SessionListSection(AdminSessionModel &draft, SectionHost &host, QObject *parent = nullptr);

    /**
     * Saves the members and their order now, after a removal or a move.
     *
     * A save that cannot start, such as while another change runs, puts the
     * rows back as saved. Its reason stays shown with the section's problems.
     */
    void saveAtOnce();

  protected:
    QStringList differences(const SettingsSnapshot &saved) const override;
    void save(const SettingsSnapshot &saved) override;
    void load(const SettingsSnapshot &saved) override;
    /// True, because a removal or a move is saved the moment it is made.
    bool savesAtOnce() const override;

  private:
    AdminSessionModel &draft_;
};

/**
 * The fields of one session, found by its id. Without an id it never counts as changed.
 *
 * Its fields are named by the session's saved row, such as
 * "sessions[0].name", because that is where its save puts the session. A new
 * session that is not saved yet counts as changed as a whole, as
 * "sessions[<row>]". Its save adds it to the end of the event's sessions, and
 * a discard drops it. Lives on the GUI thread.
 */
class SessionSection : public AdminSection
{
    Q_OBJECT
    /// The session the page shows, or empty while the list shows.
    Q_PROPERTY(QString sessionId READ sessionId WRITE setSessionId NOTIFY sessionIdChanged FINAL)

  public:
    /**
     * @param draft The sessions as edited, which outlive this section.
     * @param host The menu that runs the saves. It may still be under construction.
     * @param parent The usual QObject parent.
     */
    SessionSection(AdminSessionModel &draft, SectionHost &host, QObject *parent = nullptr);

    QString sessionId() const;
    /// Another session's page opens. The last one's save problems are about that one, so they go.
    void setSessionId(const QString &id);

  Q_SIGNALS:
    void sessionIdChanged();

  protected:
    QStringList differences(const SettingsSnapshot &saved) const override;
    void save(const SettingsSnapshot &saved) override;
    void load(const SettingsSnapshot &saved) override;
    /// Takes back the edits, or drops the session while it was never saved.
    void revert(const SettingsSnapshot &saved) override;

  private:
    /// The label names the session as saved, so it holds still while the name is typed.
    void updateLabel();

    AdminSessionModel &draft_;
    std::string session_id_;
};
} // namespace Pbox::Ui
