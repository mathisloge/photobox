// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/DeviceStatusModel.hpp"
#include <QString>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(admin);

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
    // What needs the staff's eyes comes first, and the board's order stays within each group.
    std::ranges::stable_partition(rows, [](const DeviceStatus &row) { return row.health == DeviceHealth::Error; });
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
    updateErrorKinds();
}

void DeviceStatusModel::updateErrorKinds()
{
    // The rows come in no particular order, so the kinds are sorted and each is named once.
    std::vector<int> kinds;
    for (const auto &row : rows_)
    {
        if (row.health == DeviceHealth::Error)
        {
            kinds.push_back(static_cast<int>(row.kind));
        }
    }
    std::ranges::sort(kinds);
    const auto duplicates = std::ranges::unique(kinds);
    kinds.erase(duplicates.begin(), duplicates.end());
    QVariantList error_kinds;
    std::string named;
    for (const int kind : kinds)
    {
        error_kinds.append(kind);
        named += named.empty() ? std::to_string(kind) : ", " + std::to_string(kind);
    }
    if (error_kinds != error_kinds_)
    {
        error_kinds_ = std::move(error_kinds);
        LOG_TRACE_L1(logger_admin(), "The kinds in error are now [{}]", named);
        Q_EMIT errorKindsChanged();
    }
}

QVariantList DeviceStatusModel::errorKinds() const
{
    return error_kinds_;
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
