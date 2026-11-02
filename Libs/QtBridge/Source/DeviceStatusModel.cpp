// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/DeviceStatusModel.hpp"
#include <QString>
#include <utility>

namespace Pbox::Ui
{
namespace
{
int healthOf(DeviceHealth health)
{
    switch (health)
    {
    case DeviceHealth::Connecting:
        return 0;
    case DeviceHealth::Ok:
        return 1;
    case DeviceHealth::Error:
        return 2;
    }
    return 0;
}

// Rows with the same device keep their place, so only their values change.
bool sameDevices(const std::vector<DeviceStatus> &a, const std::vector<DeviceStatus> &b)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (a[i].name != b[i].name or a[i].kind != b[i].kind)
        {
            return false;
        }
    }
    return true;
}
} // namespace

void DeviceStatusModel::setRows(std::vector<DeviceStatus> rows)
{
    replaceRows(std::move(rows));
    QVariantMap health;
    QVariantMap waiting;
    for (const auto &row : rows_)
    {
        if (row.kind == DeviceKind::Buzzer or row.kind == DeviceKind::CameraLight)
        {
            health.insert(QString::fromStdString(row.name), healthOf(row.health));
        }
        // One that could not be built has no queue here, and the status page says why.
        else if (row.kind == DeviceKind::StorageTarget and row.health != DeviceHealth::Error)
        {
            waiting.insert(QString::fromStdString(row.name), static_cast<qulonglong>(row.waiting));
        }
    }
    if (health != peripheral_health_)
    {
        peripheral_health_ = std::move(health);
        Q_EMIT peripheralHealthChanged();
    }
    if (waiting != target_waiting_)
    {
        target_waiting_ = std::move(waiting);
        Q_EMIT targetWaitingChanged();
    }
}

QVariantMap DeviceStatusModel::targetWaiting() const
{
    return target_waiting_;
}

QVariantMap DeviceStatusModel::peripheralHealth() const
{
    return peripheral_health_;
}

void DeviceStatusModel::replaceRows(std::vector<DeviceStatus> rows)
{
    if (not sameDevices(rows, rows_))
    {
        beginResetModel();
        rows_ = std::move(rows);
        endResetModel();
        return;
    }
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        if (rows[i] != rows_[i])
        {
            rows_[i] = std::move(rows[i]);
            const auto changed = index(static_cast<int>(i));
            Q_EMIT dataChanged(changed, changed);
        }
    }
}

int DeviceStatusModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant DeviceStatusModel::data(const QModelIndex &index, int role) const
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return {};
    }
    const auto &row = rows_.at(static_cast<std::size_t>(index.row()));
    switch (role)
    {
    case NameRole:
    case Qt::DisplayRole:
        return QString::fromStdString(row.name);
    case KindRole:
        return static_cast<int>(row.kind);
    case HealthRole:
        return healthOf(row.health);
    case DetailRole:
        return QString::fromStdString(row.detail);
    default:
        return {};
    }
}

QHash<int, QByteArray> DeviceStatusModel::roleNames() const
{
    return {{NameRole, "name"}, {KindRole, "kind"}, {HealthRole, "health"}, {DetailRole, "detail"}};
}
} // namespace Pbox::Ui
