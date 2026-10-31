// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/SessionListModel.hpp"
#include <algorithm>

namespace Pbox::Ui
{
void SessionListModel::setSessions(const std::vector<SessionDescription> &sessions)
{
    std::vector<Entry> entries;
    entries.reserve(sessions.size());
    std::ranges::transform(sessions, std::back_inserter(entries), [](const SessionDescription &session) {
        return Entry{.session_id = QString::fromStdString(session.id),
                     .name = QString::fromStdString(session.name),
                     .color = QColor{static_cast<QRgb>(session.color_rgb)}};
    });
    if (entries == entries_)
    {
        return;
    }
    beginResetModel();
    entries_ = std::move(entries);
    endResetModel();
}

int SessionListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(entries_.size());
}

QVariant SessionListModel::data(const QModelIndex &index, int role) const
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return {};
    }
    const auto &entry = entries_.at(static_cast<std::size_t>(index.row()));
    switch (role)
    {
    case SessionIdRole:
        return entry.session_id;
    case NameRole:
    case Qt::DisplayRole:
        return entry.name;
    case ColorRole:
        return entry.color;
    default:
        return {};
    }
}

QHash<int, QByteArray> SessionListModel::roleNames() const
{
    return {{SessionIdRole, "sessionId"}, {NameRole, "name"}, {ColorRole, "color"}};
}
} // namespace Pbox::Ui
