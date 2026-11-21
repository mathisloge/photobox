// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractListModel>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <Pbox/Box/DeviceStatusBoard.hpp>
#include <Pbox/Settings/Settings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/**
 * The storage targets the admin edits, as a copy of the box's.
 *
 * The upload queue knows a target by its id, so a saved target keeps it.
 * Nothing here is saved until its page's section saves it, but resend() acts
 * at once. The password is here for the page's field and is never logged.
 */
class StorageTargetModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminBoxModel")

  public:
    enum Role
    {
        TargetIdRole = Qt::UserRole + 1,
        UrlRole,
        UserRole,
        PasswordRole,
        /// The certificate file relative to the data folder, or empty for the system's.
        CaFileRole,
        /// Whether the box has the target saved, so its id can no longer change.
        SavedRole,
    };

    explicit StorageTargetModel(DeviceStatusBoard &status, QObject *parent = nullptr);

    /// Takes the saved targets, which all keep their ids from now on.
    void setTargets(std::vector<StorageTargetSettings> targets);
    const std::vector<StorageTargetSettings> &targets() const noexcept;

    /// A new WebDAV target with the first free id "ziel-<n>". A saved id stays taken until the next apply.
    Q_INVOKABLE void add();
    Q_INVOKABLE void remove(int row);
    /// Queues every photo of the event for a saved target again. A target that is not saved yet has no queue.
    Q_INVOKABLE void resend(int row);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    /// Refuses a new id for a saved target, an id that is taken and an empty id. The rest is for validation to judge.
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

  private:
    bool taken(std::string_view id) const;

    DeviceStatusBoard &status_;
    std::vector<StorageTargetSettings> targets_;
    std::set<std::string, std::less<>> saved_ids_;
};
} // namespace Pbox::Ui
