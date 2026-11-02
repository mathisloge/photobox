// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/EspHomeModel.hpp"
#include <algorithm>
#include <format>
#include <utility>

namespace Pbox::Ui
{
void EspHomeModel::setDevices(std::vector<EspHomeSettings> devices)
{
    beginResetModel();
    devices_ = std::move(devices);
    saved_ids_.clear();
    for (const auto &device : devices_)
    {
        saved_ids_.insert(device.id);
    }
    endResetModel();
    followLight();
}

const std::vector<EspHomeSettings> &EspHomeModel::devices() const noexcept
{
    return devices_;
}

QStringList EspHomeModel::buzzerIds() const
{
    QStringList ids;
    for (const auto &device : devices_)
    {
        if (device.kind == EspHomeKind::Buzzer)
        {
            ids.append(QString::fromStdString(device.id));
        }
    }
    return ids;
}

bool EspHomeModel::hasLight() const
{
    return has_light_;
}

void EspHomeModel::followLight()
{
    const bool found = std::ranges::contains(devices_, EspHomeKind::CameraLight, &EspHomeSettings::kind);
    if (std::exchange(has_light_, found) != found)
    {
        Q_EMIT hasLightChanged();
    }
}

bool EspHomeModel::taken(std::string_view id) const
{
    // A device with a saved id would count as saved itself, so that id waits for the next apply.
    return saved_ids_.contains(id) or std::ranges::contains(devices_, id, &EspHomeSettings::id);
}

void EspHomeModel::add(int kind)
{
    if ((kind != 0 and kind != 1) or (kind == 1 and has_light_))
    {
        return;
    }
    const auto device_kind = kind == 0 ? EspHomeKind::Buzzer : EspHomeKind::CameraLight;
    // Ids never change once saved, so a new one takes the first that nobody uses.
    // Buzzers are counted from the first. A box has one light ring, so its name needs no number.
    const std::string_view stem = device_kind == EspHomeKind::Buzzer ? "buzzer" : "licht";
    std::string id = device_kind == EspHomeKind::Buzzer ? std::format("{}-1", stem) : std::string{stem};
    for (int n = 2; taken(id); ++n)
    {
        id = std::format("{}-{}", stem, n);
    }
    const auto row = static_cast<int>(devices_.size());
    beginInsertRows({}, row, row);
    devices_.push_back({.id = std::move(id), .kind = device_kind, .url = "http://"});
    endInsertRows();
    followLight();
}

void EspHomeModel::remove(int row)
{
    if (row < 0 or row >= rowCount())
    {
        return;
    }
    beginRemoveRows({}, row, row);
    auto gone = std::move(devices_[static_cast<std::size_t>(row)]);
    devices_.erase(devices_.begin() + row);
    endRemoveRows();
    followLight();
    Q_EMIT removed(gone.id);
}

int EspHomeModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(devices_.size());
}

QVariant EspHomeModel::data(const QModelIndex &index, int role) const
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return {};
    }
    const auto &device = devices_.at(static_cast<std::size_t>(index.row()));
    switch (role)
    {
    case DeviceIdRole:
    case Qt::DisplayRole:
        return QString::fromStdString(device.id);
    case KindRole:
        return device.kind == EspHomeKind::Buzzer ? 0 : 1;
    case UrlRole:
        return QString::fromStdString(device.url);
    case SavedRole:
        return saved_ids_.contains(device.id);
    default:
        return {};
    }
}

bool EspHomeModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return false;
    }
    auto &device = devices_.at(static_cast<std::size_t>(index.row()));
    const auto wanted = value.toString().toStdString();
    if (wanted.empty())
    {
        return false;
    }
    switch (role)
    {
    case DeviceIdRole: {
        if (wanted == device.id)
        {
            return true;
        }
        // Sessions in other events may name a saved device, and the box cannot follow them there.
        if (saved_ids_.contains(device.id))
        {
            return false;
        }
        // Sessions follow a new id, so two devices with one id would merge their buzzers for good.
        if (taken(wanted))
        {
            return false;
        }
        auto old = std::exchange(device.id, wanted);
        Q_EMIT dataChanged(index, index, {role, Qt::DisplayRole});
        Q_EMIT renamed(old, device.id);
        return true;
    }
    case UrlRole:
        if (wanted == device.url)
        {
            return true;
        }
        device.url = wanted;
        break;
    default:
        return false;
    }
    Q_EMIT dataChanged(index, index, {role});
    return true;
}

Qt::ItemFlags EspHomeModel::flags(const QModelIndex &index) const
{
    if (not index.isValid())
    {
        return Qt::NoItemFlags;
    }
    return QAbstractListModel::flags(index) | Qt::ItemIsEditable;
}

QHash<int, QByteArray> EspHomeModel::roleNames() const
{
    return {{DeviceIdRole, "deviceId"}, {KindRole, "kind"}, {UrlRole, "url"}, {SavedRole, "saved"}};
}
} // namespace Pbox::Ui
