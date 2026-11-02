// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractListModel>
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
        /// The collage's template file, read-only here.
        TemplateRole,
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

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

  private:
    std::vector<SessionSettings> sessions_;
};
} // namespace Pbox::Ui
