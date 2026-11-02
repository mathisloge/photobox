// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/CameraPageModel.hpp"
#include <QStringList>
#include <QVariantMap>
#include <algorithm>

namespace Pbox::Ui
{
namespace
{
// The page tells the kinds apart by these numbers, because the admin module does not import the bridge.
static_assert(static_cast<int>(SettingKind::Choice) == 0 and static_cast<int>(SettingKind::Toggle) == 1 and
              static_cast<int>(SettingKind::Range) == 2 and static_cast<int>(SettingKind::Text) == 3 and
              static_cast<int>(SettingKind::Action) == 4);

int kindOf(const CameraSetting &setting)
{
    // Some cameras report it as a toggle, but it is something to do and never a value to keep.
    if (setting.id == "autofocus")
    {
        return static_cast<int>(SettingKind::Action);
    }
    return static_cast<int>(setting.kind);
}
} // namespace

CameraPageModel::CameraPageModel(CameraSettings *camera, QObject *parent)
    : QObject{parent}
    , camera_{camera}
    , dispatcher_{this}
{
    if (camera_ == nullptr)
    {
        read_problem_ = tr("Diese Kamera hat keine Einstellungen");
    }
}

CameraPageModel::~CameraPageModel()
{
    stdexec::sync_wait(scope_.on_empty());
}

QVariantList CameraPageModel::settings() const
{
    return setting_list_;
}

bool CameraPageModel::connected() const
{
    return connected_;
}

QString CameraPageModel::problem() const
{
    return action_problem_.isEmpty() ? read_problem_ : action_problem_;
}

bool CameraPageModel::writing() const
{
    return writes_ > 0;
}

void CameraPageModel::beginWrite()
{
    if (++writes_ == 1)
    {
        Q_EMIT writingChanged();
    }
}

void CameraPageModel::endWrite()
{
    if (--writes_ == 0)
    {
        Q_EMIT writingChanged();
    }
}

void CameraPageModel::refresh()
{
    setActionProblem({});
    readSettings();
}

void CameraPageModel::readSettings()
{
    if (camera_ == nullptr)
    {
        return;
    }
    if (std::exchange(reading_, true))
    {
        read_again_ = true;
        return;
    }
    spawnOnGui(
        scope_,
        dispatcher_,
        camera_->readSettings(),
        [this](std::vector<CameraSetting> settings) {
            reading_ = false;
            connected_ = true;
            read_problem_.clear();
            setSettings(std::move(settings));
            Q_EMIT stateChanged();
            if (std::exchange(read_again_, false))
            {
                readSettings();
            }
        },
        [this](Ended ended) {
            reading_ = false;
            read_again_ = false;
            if (ended == Ended::Failed)
            {
                connected_ = false;
                read_problem_ = tr("Keine Kamera verbunden");
                setSettings({});
                Q_EMIT stateChanged();
            }
        });
}

void CameraPageModel::apply(const QString &id, const QString &value)
{
    if (camera_ == nullptr or held_ or writing())
    {
        return;
    }
    auto wanted_id = id.toStdString();
    const auto current = std::ranges::find(settings_, wanted_id, &CameraSetting::id);
    if (current != settings_.end())
    {
        before_.try_emplace(wanted_id, current->value);
    }
    beginWrite();
    spawnOnGui(
        scope_,
        dispatcher_,
        camera_->applySetting(std::move(wanted_id), value.toStdString()),
        [this, id, value, restores = restores_]() {
            setActionProblem({});
            if (restores == restores_)
            {
                Q_EMIT applied(id, value);
            }
            endWrite();
            readSettings();
        },
        [this, id](Ended ended) {
            endWrite();
            if (ended == Ended::Failed)
            {
                setActionProblem(tr("Die Kamera hat den Wert für %1 nicht angenommen").arg(id));
                // The page goes back to what the camera really has.
                rows_outdated_ = true;
                readSettings();
            }
        });
}

void CameraPageModel::focusNow()
{
    if (camera_ == nullptr or held_)
    {
        return;
    }
    spawnOnGui(
        scope_,
        dispatcher_,
        camera_->focusNow(),
        [this]() { setActionProblem({}); },
        [this](Ended ended) {
            if (ended == Ended::Failed)
            {
                setActionProblem(tr("Die Kamera konnte nicht scharfstellen"));
            }
        });
}

void CameraPageModel::restore(const std::map<std::string, std::string> &saved)
{
    ++restores_;
    // Without a change there is nothing to take back, and a discard leaves the camera alone.
    if (camera_ == nullptr or before_.empty())
    {
        return;
    }
    camera_->setDesiredSettings(saved);
    const auto before = std::exchange(before_, {});
    std::vector<std::pair<std::string, std::string>> back;
    // In the order the camera gets them on every connect, because one setting can depend on another.
    for (const auto curated : kCuratedSettings)
    {
        const std::string id{curated};
        const auto old = before.find(id);
        if (old == before.end())
        {
            continue;
        }
        const auto wanted = saved.find(id);
        back.emplace_back(id, wanted != saved.end() ? wanted->second : old->second);
        // The next value given remembers this one, even before the camera answers about its settings.
        const auto setting = std::ranges::find(settings_, id, &CameraSetting::id);
        if (setting != settings_.end())
        {
            setting->value = back.back().second;
        }
    }
    // The rows still show what the camera had until now.
    rows_outdated_ = true;
    std::ranges::reverse(back);
    beginWrite();
    applyNext(std::move(back), false);
}

void CameraPageModel::applyNext(std::vector<std::pair<std::string, std::string>> rest, bool failed)
{
    if (rest.empty())
    {
        setActionProblem(failed ? tr("Die Kamera hat nicht alle Werte zurückgenommen") : QString{});
        endWrite();
        readSettings();
        return;
    }
    auto [id, value] = std::move(rest.back());
    rest.pop_back();
    spawnOnGui(
        scope_,
        dispatcher_,
        camera_->applySetting(std::move(id), std::move(value)),
        [this, rest, failed]() { applyNext(rest, failed); },
        [this, rest](Ended ended) {
            // One value it cannot take must not keep the others from going back.
            if (ended == Ended::Failed)
            {
                applyNext(rest, true);
            }
            else
            {
                endWrite();
            }
        });
}

void CameraPageModel::forgetChanges()
{
    before_.clear();
}

void CameraPageModel::setHeld(bool held)
{
    held_ = held;
}

void CameraPageModel::setSettings(std::vector<CameraSetting> settings)
{
    // The rows are built anew from this list, so an answer that changes nothing must not disturb them.
    if (settings == settings_ and not std::exchange(rows_outdated_, false))
    {
        return;
    }
    settings_ = std::move(settings);
    setting_list_.clear();
    for (const auto &setting : settings_)
    {
        QStringList choices;
        for (const auto &choice : setting.choices)
        {
            choices.append(QString::fromStdString(choice));
        }
        setting_list_.append(QVariantMap{{QStringLiteral("id"), QString::fromStdString(setting.id)},
                                         {QStringLiteral("label"), QString::fromStdString(setting.label)},
                                         {QStringLiteral("kind"), kindOf(setting)},
                                         {QStringLiteral("value"), QString::fromStdString(setting.value)},
                                         {QStringLiteral("choices"), choices},
                                         {QStringLiteral("readOnly"), setting.read_only}});
    }
    Q_EMIT settingsChanged();
}

void CameraPageModel::setActionProblem(QString problem)
{
    if (std::exchange(action_problem_, std::move(problem)) != action_problem_)
    {
        Q_EMIT stateChanged();
    }
}
} // namespace Pbox::Ui
