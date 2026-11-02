// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminSessionModel.hpp"
#include <QColor>
#include <QStringList>
#include <algorithm>
#include <format>
#include <utility>

namespace Pbox::Ui
{
namespace
{
int printModeOf(PrintMode mode)
{
    switch (mode)
    {
    case PrintMode::Off:
        return 0;
    case PrintMode::OnRequest:
        return 1;
    case PrintMode::Always:
        return 2;
    }
    return 1;
}

QStringList textList(const std::vector<std::string> &texts)
{
    QStringList list;
    for (const auto &text : texts)
    {
        list.append(QString::fromStdString(text));
    }
    return list;
}

PrintMode printModeFrom(int value)
{
    switch (value)
    {
    case 0:
        return PrintMode::Off;
    case 2:
        return PrintMode::Always;
    default:
        return PrintMode::OnRequest;
    }
}
} // namespace

void AdminSessionModel::setSessions(std::vector<SessionSettings> sessions)
{
    beginResetModel();
    sessions_ = std::move(sessions);
    // A template may have changed on the way, so it is read again when the editor shows.
    available_slots_.clear();
    endResetModel();
}

const std::vector<SessionSettings> &AdminSessionModel::sessions() const noexcept
{
    return sessions_;
}

void AdminSessionModel::add()
{
    // Ids never change once saved, so a new one takes the first number nobody uses.
    std::string id;
    for (int n = 1; id.empty(); ++n)
    {
        auto candidate = std::format("session-{}", n);
        if (std::ranges::none_of(sessions_, [&](const SessionSettings &s) { return s.id == candidate; }))
        {
            id = std::move(candidate);
        }
    }
    const auto row = static_cast<int>(sessions_.size());
    beginInsertRows({}, row, row);
    sessions_.push_back({.id = std::move(id), .name = "Neue Session"});
    endInsertRows();
}

void AdminSessionModel::remove(int row)
{
    if (row < 0 or row >= rowCount())
    {
        return;
    }
    beginRemoveRows({}, row, row);
    available_slots_.erase(sessions_[static_cast<std::size_t>(row)].id);
    sessions_.erase(sessions_.begin() + row);
    endRemoveRows();
}

void AdminSessionModel::move(int from, int to)
{
    if (from < 0 or from >= rowCount() or to < 0 or to >= rowCount() or from == to)
    {
        return;
    }
    // Qt counts the destination before the move, so a step down lands one further.
    const int destination = to > from ? to + 1 : to;
    beginMoveRows({}, from, from, {}, destination);
    auto moved = std::move(sessions_[static_cast<std::size_t>(from)]);
    sessions_.erase(sessions_.begin() + from);
    sessions_.insert(sessions_.begin() + to, std::move(moved));
    endMoveRows();
}

void AdminSessionModel::dropTrigger(const std::string &buzzer_id)
{
    for (std::size_t row = 0; row < sessions_.size(); ++row)
    {
        if (std::erase(sessions_[row].triggers, buzzer_id) > 0)
        {
            const auto changed = index(static_cast<int>(row));
            Q_EMIT dataChanged(changed, changed, {TriggersRole});
        }
    }
}

void AdminSessionModel::renameTrigger(const std::string &from, const std::string &to)
{
    for (std::size_t row = 0; row < sessions_.size(); ++row)
    {
        auto &triggers = sessions_[row].triggers;
        if (std::ranges::contains(triggers, from))
        {
            std::ranges::replace(triggers, from, to);
            const auto changed = index(static_cast<int>(row));
            Q_EMIT dataChanged(changed, changed, {TriggersRole});
        }
    }
}

int AdminSessionModel::rowOf(const std::string &session_id) const
{
    const auto session = std::ranges::find(sessions_, session_id, &SessionSettings::id);
    return session != sessions_.end() ? static_cast<int>(session - sessions_.begin()) : -1;
}

void AdminSessionModel::setAvailableSlots(int row, std::vector<std::string> slots)
{
    if (row < 0 or row >= rowCount())
    {
        return;
    }
    available_slots_.insert_or_assign(sessions_[static_cast<std::size_t>(row)].id, std::move(slots));
    const auto changed = index(row);
    Q_EMIT dataChanged(changed, changed, {AvailableSlotsRole});
}

int AdminSessionModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(sessions_.size());
}

QVariant AdminSessionModel::data(const QModelIndex &index, int role) const
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return {};
    }
    const auto &session = sessions_.at(static_cast<std::size_t>(index.row()));
    switch (role)
    {
    case SessionIdRole:
        return QString::fromStdString(session.id);
    case NameRole:
    case Qt::DisplayRole:
        return QString::fromStdString(session.name);
    case ColorRole:
        return QColor{static_cast<QRgb>(session.color.rgb)};
    case PrintModeRole:
        return printModeOf(session.print);
    case MaxCopiesRole:
        return session.max_copies;
    case IsCollageRole:
        return session.collage.has_value();
    case TriggersRole:
        return textList(session.triggers);
    case TemplateRole:
        if (session.collage.has_value())
        {
            return QString::fromStdString(session.collage->template_file.generic_string());
        }
        return QString{};
    case SlotsRole:
        return session.collage.has_value() ? textList(session.collage->slots) : QStringList{};
    case CaptureModeRole:
        return session.collage.has_value() and session.collage->capture == CaptureMode::Manual ? 1 : 0;
    case AvailableSlotsRole: {
        const auto known = available_slots_.find(session.id);
        return known != available_slots_.end() ? textList(known->second) : QStringList{};
    }
    default:
        return {};
    }
}

bool AdminSessionModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (not checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
    {
        return false;
    }
    auto &session = sessions_.at(static_cast<std::size_t>(index.row()));
    switch (role)
    {
    case NameRole:
        session.name = value.toString().toStdString();
        break;
    case ColorRole: {
        const auto color = value.value<QColor>();
        if (not color.isValid())
        {
            return false;
        }
        session.color.rgb = color.rgb() & 0xFFFFFFu;
        break;
    }
    case PrintModeRole: {
        bool number{false};
        const int mode = value.toInt(&number);
        if (not number or mode < 0 or mode > 2)
        {
            return false;
        }
        session.print = printModeFrom(mode);
        break;
    }
    case MaxCopiesRole:
        session.max_copies = value.toInt();
        break;
    case TriggersRole:
        session.triggers.clear();
        for (const auto &trigger : value.toStringList())
        {
            session.triggers.push_back(trigger.toStdString());
        }
        break;
    case TemplateRole: {
        const std::filesystem::path wanted{value.toString().toStdString()};
        if (wanted.empty())
        {
            session.collage.reset();
        }
        else if (not session.collage.has_value())
        {
            session.collage = CollageSettings{.template_file = wanted, .slots = {}};
        }
        else if (session.collage->template_file != wanted)
        {
            // The slots of another template mean nothing here. How the photos start has nothing to do with it.
            session.collage->template_file = wanted;
            session.collage->slots.clear();
        }
        available_slots_.erase(session.id);
        Q_EMIT dataChanged(index, index, {TemplateRole, IsCollageRole, SlotsRole, CaptureModeRole, AvailableSlotsRole});
        return true;
    }
    case SlotsRole:
        if (not session.collage.has_value())
        {
            return false;
        }
        session.collage->slots.clear();
        for (const auto &slot : value.toStringList())
        {
            session.collage->slots.push_back(slot.toStdString());
        }
        break;
    case CaptureModeRole: {
        bool number{false};
        const int mode = value.toInt(&number);
        if (not session.collage.has_value() or not number or mode < 0 or mode > 1)
        {
            return false;
        }
        session.collage->capture = mode == 1 ? CaptureMode::Manual : CaptureMode::Automatic;
        break;
    }
    default:
        return false;
    }
    Q_EMIT dataChanged(index, index, {role});
    return true;
}

Qt::ItemFlags AdminSessionModel::flags(const QModelIndex &index) const
{
    if (not index.isValid())
    {
        return Qt::NoItemFlags;
    }
    return QAbstractListModel::flags(index) | Qt::ItemIsEditable;
}

QHash<int, QByteArray> AdminSessionModel::roleNames() const
{
    return {{SessionIdRole, "sessionId"},
            {NameRole, "name"},
            {ColorRole, "color"},
            {PrintModeRole, "printMode"},
            {MaxCopiesRole, "maxCopies"},
            {IsCollageRole, "isCollage"},
            {TriggersRole, "triggers"},
            {TemplateRole, "templateFile"},
            {SlotsRole, "slots"},
            {CaptureModeRole, "captureMode"},
            {AvailableSlotsRole, "availableSlots"}};
}
} // namespace Pbox::Ui
