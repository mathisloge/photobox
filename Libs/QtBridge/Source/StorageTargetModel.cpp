// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/StorageTargetModel.hpp"
#include <algorithm>
#include <format>
#include <utility>

namespace Pbox::Ui
{
namespace
{
// Sets a text and says whether it changed.
bool changeText(std::string &text, std::string wanted)
{
    if (text == wanted)
    {
        return false;
    }
    text = std::move(wanted);
    return true;
}
} // namespace

StorageTargetModel::StorageTargetModel(BoxController &controller, QObject *parent)
    : QAbstractListModel{parent}
    , controller_{controller}
{}

void StorageTargetModel::setTargets(std::vector<StorageTargetSettings> targets)
{
    beginResetModel();
    targets_ = std::move(targets);
    saved_ids_.clear();
    for (const auto &target : targets_)
    {
        saved_ids_.insert(target.id);
    }
    endResetModel();
}

const std::vector<StorageTargetSettings> &StorageTargetModel::targets() const noexcept
{
    return targets_;
}

bool StorageTargetModel::taken(std::string_view id) const
{
    // A target with a saved id would count as saved itself, so that id waits for the next apply.
    return saved_ids_.contains(id) or std::ranges::contains(targets_, id, &StorageTargetSettings::id);
}

void StorageTargetModel::add()
{
    // Ids never change once saved, so a new one takes the first number nobody uses.
    auto id = std::string{"ziel-1"};
    for (int n = 2; taken(id); ++n)
    {
        id = std::format("ziel-{}", n);
    }
    const auto row = static_cast<int>(targets_.size());
    beginInsertRows({}, row, row);
    targets_.push_back({.id = std::move(id), .webdav = WebDavSettings{.url = "https://", .user = {}, .password = {}}});
    endInsertRows();
}

void StorageTargetModel::remove(int row)
{
    if (row < 0 or row >= rowCount())
    {
        return;
    }
    beginRemoveRows({}, row, row);
    targets_.erase(targets_.begin() + row);
    endRemoveRows();
}

void StorageTargetModel::resend(int row)
{
    if (row < 0 or row >= rowCount())
    {
        return;
    }
    const auto &id = targets_[static_cast<std::size_t>(row)].id;
    if (saved_ids_.contains(id))
    {
        controller_.resend(id);
    }
}

int StorageTargetModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(targets_.size());
}

QVariant StorageTargetModel::data(const QModelIndex &index, int role) const
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return {};
    }
    const auto &target = targets_.at(static_cast<std::size_t>(index.row()));
    // Saved by hand, a target may name no kind yet. Its fields are then simply empty.
    const auto webdav = target.webdav.value_or(WebDavSettings{});
    switch (role)
    {
    case TargetIdRole:
    case Qt::DisplayRole:
        return QString::fromStdString(target.id);
    case UrlRole:
        return QString::fromStdString(webdav.url);
    case UserRole:
        return QString::fromStdString(webdav.user);
    case PasswordRole:
        return QString::fromStdString(webdav.password);
    case CaFileRole:
        return QString::fromStdString(webdav.ca_file.value_or(std::filesystem::path{}).generic_string());
    case SavedRole:
        return saved_ids_.contains(target.id);
    default:
        return {};
    }
}

bool StorageTargetModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return false;
    }
    auto &target = targets_.at(static_cast<std::size_t>(index.row()));
    auto wanted = value.toString().toStdString();
    if (role == TargetIdRole)
    {
        if (wanted == target.id)
        {
            return true;
        }
        // The upload queue names a saved target by its id, so its waiting photos would be lost with it.
        if (wanted.empty() or saved_ids_.contains(target.id) or taken(wanted))
        {
            return false;
        }
        target.id = std::move(wanted);
        Q_EMIT dataChanged(index, index, {role, Qt::DisplayRole});
        return true;
    }
    if (role != UrlRole and role != UserRole and role != PasswordRole and role != CaFileRole)
    {
        return false;
    }
    auto &webdav = target.webdav.has_value() ? *target.webdav : target.webdav.emplace();
    bool changed{false};
    switch (role)
    {
    case UrlRole:
        changed = changeText(webdav.url, std::move(wanted));
        break;
    case UserRole:
        changed = changeText(webdav.user, std::move(wanted));
        break;
    case PasswordRole:
        changed = changeText(webdav.password, std::move(wanted));
        break;
    default: {
        // No file means the system's certificates, which the settings say by having none.
        const std::optional<std::filesystem::path> file =
            wanted.empty() ? std::nullopt : std::optional<std::filesystem::path>{wanted};
        changed = std::exchange(webdav.ca_file, file) != file;
        break;
    }
    }
    if (changed)
    {
        Q_EMIT dataChanged(index, index, {role});
    }
    return true;
}

Qt::ItemFlags StorageTargetModel::flags(const QModelIndex &index) const
{
    if (not index.isValid())
    {
        return Qt::NoItemFlags;
    }
    return QAbstractListModel::flags(index) | Qt::ItemIsEditable;
}

QHash<int, QByteArray> StorageTargetModel::roleNames() const
{
    return {{TargetIdRole, "targetId"},
            {UrlRole, "url"},
            {UserRole, "user"},
            {PasswordRole, "password"},
            {CaFileRole, "caFile"},
            {SavedRole, "saved"}};
}
} // namespace Pbox::Ui
