// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/CameraPageModel.hpp"
#include <QStringList>
#include <QVariantMap>
#include <algorithm>
#include <optional>
#include <utility>
#include <boost/scope/scope_exit.hpp>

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

CameraPageModel::CameraPageModel(CameraSettings *camera, AdminEventModel &draft, SectionHost &host, QObject *parent)
    : QObject{parent}
    , camera_{camera}
    , section_{*this, draft, host, this}
{
    if (camera_ == nullptr)
    {
        read_problem_ = tr("Diese Kamera hat keine Einstellungen");
    }
}

QVariantList CameraPageModel::settings() const
{
    return setting_list_;
}

bool CameraPageModel::connected() const
{
    return connected_;
}

bool CameraPageModel::keepingFails() const
{
    return keeping_fails_;
}

QString CameraPageModel::problem() const
{
    return action_problem_.isEmpty() ? read_problem_ : action_problem_;
}

bool CameraPageModel::writing() const
{
    return writes_ > 0;
}

QString CameraPageModel::pendingSetting() const
{
    return pending_setting_;
}

AdminSection *CameraPageModel::section()
{
    return &section_;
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
    tasks_.run(readCamera());
}

void CameraPageModel::apply(const QString &id, const QString &value)
{
    if (camera_ == nullptr or held_ or writing())
    {
        return;
    }
    const auto wanted_id = id.toStdString();
    const auto current = std::ranges::find(settings_, wanted_id, &CameraSetting::id);
    if (current != settings_.end())
    {
        before_.try_emplace(wanted_id, current->value);
    }
    // Set before the write starts, so the section counts it as changed from the first word on.
    pending_setting_ = id;
    beginWrite();
    tasks_.run(writeValue(id, value, restores_));
}

void CameraPageModel::focusNow()
{
    if (camera_ == nullptr or held_)
    {
        return;
    }
    tasks_.run(focus());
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
    beginWrite();
    tasks_.run(restoreValues(std::move(back)));
}

GuiTask<void> CameraPageModel::readCamera()
{
    while (true)
    {
        bool again{false};
        std::optional<std::vector<CameraSetting>> settings;
        {
            // The next refresh may read again as soon as this one is answered, also when the box shut down first.
            const boost::scope::scope_exit answered{[this] {
                reading_ = false;
                read_again_ = false;
            }};
            try
            {
                settings = co_await tasks_.answer(camera_->readSettings());
                again = read_again_;
            }
            catch (...)
            {
                // A failure leaves the answer empty.
            }
        }
        if (not settings.has_value())
        {
            connected_ = false;
            keeping_fails_ = false;
            read_problem_ = tr("Keine Kamera verbunden");
            setSettings({});
            Q_EMIT stateChanged();
            co_return;
        }
        connected_ = true;
        keeping_fails_ = camera_->photoKeeping() == PhotoKeeping::NotPossible;
        read_problem_.clear();
        setSettings(std::move(*settings));
        Q_EMIT stateChanged();
        // A refresh asked for while this read waited reads once more, so the page ends up with what the camera has now.
        if (not again)
        {
            co_return;
        }
        // A read that began while this one showed its answer takes the repeat over.
        if (reading_)
        {
            read_again_ = true;
            co_return;
        }
        reading_ = true;
    }
}

GuiTask<void> CameraPageModel::writeValue(QString id, QString value, std::uint64_t restores)
{
    bool refused{false};
    // A taken value is handed on before the write ends, and a refused one only after it, as the page expects.
    {
        // The write ends on every way out, also when the box shut down first. The value is answered then.
        const boost::scope::scope_exit write_done{[this] {
            pending_setting_.clear();
            endWrite();
        }};
        try
        {
            co_await tasks_.answer(camera_->applySetting(id.toStdString(), value.toStdString()));
        }
        catch (...)
        {
            refused = true;
        }
        if (not refused)
        {
            setActionProblem({});
            if (restores == restores_)
            {
                Q_EMIT applied(id, value);
            }
        }
    }
    if (refused)
    {
        setActionProblem(tr("Die Kamera hat den Wert für %1 nicht angenommen").arg(id));
        // The page goes back to what the camera really has.
        rows_outdated_ = true;
    }
    readSettings();
}

GuiTask<void> CameraPageModel::focus()
{
    try
    {
        co_await tasks_.answer(camera_->focusNow());
    }
    catch (...)
    {
        setActionProblem(tr("Die Kamera konnte nicht scharfstellen"));
        co_return;
    }
    setActionProblem({});
}

GuiTask<void> CameraPageModel::restoreValues(std::vector<std::pair<std::string, std::string>> back)
{
    bool failed{false};
    {
        // The write ends on every way out, also when the box shut down first.
        const boost::scope::scope_exit write_done{[this] { endWrite(); }};
        for (auto &[id, value] : back)
        {
            try
            {
                co_await tasks_.answer(camera_->applySetting(std::move(id), std::move(value)));
            }
            catch (...)
            {
                // One value it cannot take must not keep the others from going back.
                failed = true;
            }
        }
        setActionProblem(failed ? tr("Die Kamera hat nicht alle Werte zurückgenommen") : QString{});
    }
    readSettings();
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
