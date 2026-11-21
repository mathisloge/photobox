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
 * Which sessions the event has, and their order. A new one joins with its draft fields, the others keep their saved
 * ones.
 *
 * Its fields are "sessions" while the members or their order differ, and
 * "sessions[<row>]" for each new row. A session's own fields belong to its
 * page. Lives on the GUI thread.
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

  protected:
    QStringList differences(const SettingsSnapshot &saved) const override;
    void save(const SettingsSnapshot &saved) override;
    void load(const SettingsSnapshot &saved) override;

  private:
    AdminSessionModel &draft_;
};

/**
 * The fields of one session, found by its id. Without an id it never counts as changed.
 *
 * Its fields are named by the session's saved row, such as
 * "sessions[0].name", because that is where its save puts the session. A
 * session that is not saved yet belongs to the list, so it never counts as
 * changed here either. Lives on the GUI thread.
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

  private:
    /// The label names the session as saved, so it holds still while the name is typed.
    void updateLabel();

    AdminSessionModel &draft_;
    std::string session_id_;
};
} // namespace Pbox::Ui
