// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractListModel>
#include <QStringList>
#include <map>
#include <string>
#include <vector>
#include <Pbox/Settings/Settings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include "AdminSection.hpp"
#include "SessionSections.hpp"

namespace Pbox::Ui
{
/**
 * The sessions the admin edits, as a copy of the event's.
 *
 * Nothing here is saved until a section saves it. The list section saves a
 * removal or a move at once, the session section saves one session's fields,
 * and a new session with them. Lives on the GUI thread.
 */
class AdminSessionModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminViewModel")
    /// What the Sessions page saves while its list shows: the members and their order, at once.
    Q_PROPERTY(Pbox::Ui::AdminSection *listSection READ listSection CONSTANT FINAL)
    /// What a session's page saves and discards: the fields of the session its sessionId names.
    Q_PROPERTY(Pbox::Ui::AdminSection *sessionSection READ sessionSection CONSTANT FINAL)

  public:
    enum Role
    {
        SessionIdRole = Qt::UserRole + 1,
        NameRole,
        ColorRole,
        /// 0 off, 1 on request, 2 always.
        PrintModeRole,
        MaxCopiesRole,
        IsCollageRole,
        /// The ids of the buzzers that start the session, as a QStringList.
        TriggersRole,
        /// The collage's template file relative to the event folder. A session with one is a collage, and empty ends
        /// it.
        TemplateRole,
        /// The ids of the template's slots it fills, in the order the photos are taken, as a QStringList.
        SlotsRole,
        /// 0 the next photo starts on its own, 1 it waits for a press.
        CaptureModeRole,
        /// Every slot the template has, as a QStringList. Only known once the template was read.
        AvailableSlotsRole,
    };

    /**
     * @param host The menu that saves the sections. It may still be under construction.
     * @param parent The usual QObject parent.
     */
    explicit AdminSessionModel(SectionHost &host, QObject *parent = nullptr);
    AdminSessionModel(const AdminSessionModel &) = delete;
    AdminSessionModel &operator=(const AdminSessionModel &) = delete;
    AdminSessionModel(AdminSessionModel &&) = delete;
    AdminSessionModel &operator=(AdminSessionModel &&) = delete;
    ~AdminSessionModel() override = default;

    SessionListSection *listSection();
    SessionSection *sessionSection();

    void setSessions(std::vector<SessionSettings> sessions);
    /**
     * Takes the saved members and their order. Each session that remains keeps its draft fields.
     *
     * A session only drafted goes, and one removed comes back as saved.
     */
    void resetOrder(const std::vector<SessionSettings> &saved);
    /// Brings back one session's saved fields, found by its id. The other rows stay as they are.
    void resetSession(const SessionSettings &saved);
    const std::vector<SessionSettings> &sessions() const noexcept;

    /**
     * A single-photo session with the first free id "session-<n>", only in the draft.
     *
     * Its page saves it into the event, or drops it with a discard.
     *
     * @return The new session's id.
     */
    Q_INVOKABLE QString add();
    /// Removes a session and saves the list at once. A save that cannot start brings the session back.
    Q_INVOKABLE void remove(int row);
    /// Moves a session and saves the order at once. A save that cannot start moves it back.
    Q_INVOKABLE void move(int from, int to);
    /// Removes a row from the draft only, such as a new session whose page drops it.
    void removeDraft(int row);
    /// The names of the sessions whose triggers name this buzzer, in order.
    Q_INVOKABLE QStringList sessionsUsing(const QString &buzzer_id) const;
    /// The row of a session, or -1. An answer that took a while finds its session this way, even after a move.
    int rowOf(const std::string &session_id) const;
    /// Remembers what a template holds, for the admin to choose from. It is not saved.
    void setAvailableSlots(int row, std::vector<std::string> slots);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

  Q_SIGNALS:
    /// A section read its part of the draft again, after a save that changed the file or a discard.
    void reloaded();

  private:
    void moveDraft(int from, int to);

    std::vector<SessionSettings> sessions_;
    // By session id, so the lists stay with their sessions when rows move.
    std::map<std::string, std::vector<std::string>> available_slots_;
    // After the draft they read.
    SessionListSection list_section_;
    SessionSection session_section_;
};
} // namespace Pbox::Ui
