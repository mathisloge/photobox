// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractListModel>
#include <map>
#include <string>
#include <vector>
#include <Pbox/Settings/Settings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/**
 * The sessions the admin edits, as a copy of the event's.
 *
 * Nothing here is saved until the admin applies the event, so editing is
 * free to go back and forth.
 */
class AdminSessionModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminViewModel")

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

    using QAbstractListModel::QAbstractListModel;

    void setSessions(std::vector<SessionSettings> sessions);
    const std::vector<SessionSettings> &sessions() const noexcept;

    /// A single-photo session with the first free id "session-<n>".
    Q_INVOKABLE void add();
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE void move(int from, int to);
    /// Takes a buzzer out of every session, such as when the buzzer goes from the box.
    void dropTrigger(const std::string &buzzer_id);
    /// Follows a buzzer whose id the admin changed before it was saved.
    void renameTrigger(const std::string &from, const std::string &to);
    /// The row of a session, or -1. An answer that took a while finds its session this way, even after a move.
    int rowOf(const std::string &session_id) const;
    /// Remembers what a template holds, for the admin to choose from. It is not saved.
    void setAvailableSlots(int row, std::vector<std::string> slots);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

  private:
    std::vector<SessionSettings> sessions_;
    // By session id, so the lists stay with their sessions when rows move.
    std::map<std::string, std::vector<std::string>> available_slots_;
};
} // namespace Pbox::Ui
