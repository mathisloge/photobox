// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractListModel>
#include <QColor>
#include <vector>
#include <Pbox/Core/GuestState.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/// The sessions guests can start, one entry per button.
class SessionListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by GuestViewModel")

  public:
    enum Role
    {
        SessionIdRole = Qt::UserRole + 1,
        NameRole,
        ColorRole,
    };

    using QAbstractListModel::QAbstractListModel;

    /// Resets the model only when the list really changed, so buttons do not flicker.
    void setSessions(const std::vector<SessionDescription> &sessions);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

  private:
    struct Entry
    {
        QString session_id;
        QString name;
        QColor color;
        bool operator==(const Entry &) const = default;
    };
    std::vector<Entry> entries_;
};
} // namespace Pbox::Ui
