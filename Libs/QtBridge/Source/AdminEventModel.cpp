// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminEventModel.hpp"
#include <QDate>
#include <utility>

namespace Pbox::Ui
{
namespace
{
int secondsOf(std::chrono::seconds seconds)
{
    return static_cast<int>(seconds.count());
}

// A date that does not parse differs from every saved one, because it would not save as typed.
EventPart detailsPart()
{
    return {
        .waits_for_guests = true,
        .copy =
            [](const EventSettings &draft, EventSettings &into) {
                into.name = draft.name;
                into.date = draft.date;
            },
        .differences =
            [](const EventSettings &saved, const AdminEventModel &draft) {
                QStringList fields;
                if (saved.name != draft.draft().name)
                {
                    fields.append(QStringLiteral("name"));
                }
                if (draft.dateProblem().has_value() or saved.date != draft.draft().date)
                {
                    fields.append(QStringLiteral("date"));
                }
                return fields;
            },
        .reset = &AdminEventModel::resetDetails,
        .blocker = [](const AdminEventModel &draft) { return draft.dateProblem(); },
    };
}

EventPart timingPart()
{
    return {
        .waits_for_guests = true,
        .copy =
            [](const EventSettings &draft, EventSettings &into) {
                into.countdown = draft.countdown;
                into.preview_duration = draft.preview_duration;
                into.print_confirm_delay = draft.print_confirm_delay;
                into.download_duration = draft.download_duration;
                into.shot_preview_duration = draft.shot_preview_duration;
                into.next_shot_timeout = draft.next_shot_timeout;
                into.capture_timeout = draft.capture_timeout;
            },
        .differences =
            [](const EventSettings &saved, const AdminEventModel &model) {
                const auto &draft = model.draft();
                QStringList fields;
                const auto compare = [&fields](std::chrono::seconds before, std::chrono::seconds after, QString name) {
                    if (before != after)
                    {
                        fields.append(std::move(name));
                    }
                };
                compare(saved.countdown, draft.countdown, QStringLiteral("countdown"));
                compare(saved.preview_duration, draft.preview_duration, QStringLiteral("preview_duration"));
                compare(saved.print_confirm_delay, draft.print_confirm_delay, QStringLiteral("print_confirm_delay"));
                compare(saved.download_duration, draft.download_duration, QStringLiteral("download_duration"));
                compare(
                    saved.shot_preview_duration, draft.shot_preview_duration, QStringLiteral("shot_preview_duration"));
                compare(saved.next_shot_timeout, draft.next_shot_timeout, QStringLiteral("next_shot_timeout"));
                compare(saved.capture_timeout, draft.capture_timeout, QStringLiteral("capture_timeout"));
                return fields;
            },
        .reset = &AdminEventModel::resetTimings,
    };
}

// The fields are named as the settings' checks name them, such as "theme.title_font".
EventPart lookPart()
{
    return {
        .waits_for_guests = true,
        .copy = [](const EventSettings &draft, EventSettings &into) { into.theme = draft.theme; },
        .differences =
            [](const EventSettings &saved, const AdminEventModel &model) {
                const auto &before = saved.theme;
                const auto &after = model.draft().theme;
                QStringList fields;
                if (before.paper != after.paper)
                {
                    fields.append(QStringLiteral("theme.paper"));
                }
                if (before.ink != after.ink)
                {
                    fields.append(QStringLiteral("theme.ink"));
                }
                if (before.accent != after.accent)
                {
                    fields.append(QStringLiteral("theme.accent"));
                }
                if (before.title_font != after.title_font)
                {
                    fields.append(QStringLiteral("theme.title_font"));
                }
                return fields;
            },
        .reset = &AdminEventModel::resetLook,
    };
}
} // namespace

AdminEventModel::AdminEventModel(SectionHost &host, QObject *parent)
    : QObject{parent}
    , details_section_{tr("Event"), detailsPart(), *this, host, this}
    , timing_section_{tr("Ablauf"), timingPart(), *this, host, this}
    , look_section_{tr("Aussehen"), lookPart(), *this, host, this}
{}

QString AdminEventModel::dateText(const std::optional<std::chrono::year_month_day> &date)
{
    if (not date.has_value())
    {
        return {};
    }
    return QDate{static_cast<int>(date->year()),
                 static_cast<int>(static_cast<unsigned>(date->month())),
                 static_cast<int>(static_cast<unsigned>(date->day()))}
        .toString(Qt::ISODate);
}

std::optional<std::chrono::year_month_day> AdminEventModel::parseDate(const QString &text)
{
    const auto parsed = QDate::fromString(text, Qt::ISODate);
    if (not parsed.isValid() or parsed.toString(Qt::ISODate) != text)
    {
        return std::nullopt;
    }
    return std::chrono::year{parsed.year()} / static_cast<unsigned>(parsed.month()) /
           static_cast<unsigned>(parsed.day());
}

SettingsProblem AdminEventModel::wrongDate()
{
    return {.file = {}, .line = std::nullopt, .field = "date", .message = "must be a date like 2026-11-14"};
}

QString AdminEventModel::name() const
{
    return QString::fromStdString(draft_.name);
}

void AdminEventModel::setName(const QString &name)
{
    Q_EMIT touched();
    const auto wanted = name.toStdString();
    if (std::exchange(draft_.name, wanted) != wanted)
    {
        Q_EMIT changed();
    }
}

QString AdminEventModel::date() const
{
    // A half typed date stays in the field, so editing another field does not wipe it.
    if (date_problem_.has_value())
    {
        return typed_date_;
    }
    return dateText(draft_.date);
}

void AdminEventModel::setDate(const QString &date)
{
    Q_EMIT touched();
    if (date.isEmpty())
    {
        draft_.date.reset();
    }
    else
    {
        const auto parsed = parseDate(date);
        // A half typed date keeps the last good one, the field says what is wrong, and nothing applies meanwhile.
        if (not parsed.has_value())
        {
            // date() shows what was typed, so a new key changes it.
            if (std::exchange(typed_date_, date) != date)
            {
                Q_EMIT changed();
            }
            // Each key would otherwise rebuild the same list.
            if (not std::exchange(date_problem_, wrongDate()).has_value())
            {
                Q_EMIT dateProblemChanged();
            }
            return;
        }
        draft_.date = *parsed;
    }
    if (std::exchange(date_problem_, std::nullopt).has_value())
    {
        Q_EMIT dateProblemChanged();
    }
    Q_EMIT changed();
}

void AdminEventModel::setSeconds(std::chrono::seconds &field, int seconds)
{
    Q_EMIT touched();
    if (std::exchange(field, std::chrono::seconds{seconds}) != std::chrono::seconds{seconds})
    {
        Q_EMIT changed();
    }
}

int AdminEventModel::countdown() const
{
    return secondsOf(draft_.countdown);
}

void AdminEventModel::setCountdown(int seconds)
{
    setSeconds(draft_.countdown, seconds);
}

int AdminEventModel::previewDuration() const
{
    return secondsOf(draft_.preview_duration);
}

void AdminEventModel::setPreviewDuration(int seconds)
{
    setSeconds(draft_.preview_duration, seconds);
}

int AdminEventModel::printConfirmDelay() const
{
    return secondsOf(draft_.print_confirm_delay);
}

void AdminEventModel::setPrintConfirmDelay(int seconds)
{
    setSeconds(draft_.print_confirm_delay, seconds);
}

int AdminEventModel::downloadDuration() const
{
    return secondsOf(draft_.download_duration);
}

void AdminEventModel::setDownloadDuration(int seconds)
{
    setSeconds(draft_.download_duration, seconds);
}

int AdminEventModel::shotPreviewDuration() const
{
    return secondsOf(draft_.shot_preview_duration);
}

void AdminEventModel::setShotPreviewDuration(int seconds)
{
    setSeconds(draft_.shot_preview_duration, seconds);
}

int AdminEventModel::nextShotTimeout() const
{
    return secondsOf(draft_.next_shot_timeout);
}

void AdminEventModel::setNextShotTimeout(int seconds)
{
    setSeconds(draft_.next_shot_timeout, seconds);
}

int AdminEventModel::captureTimeout() const
{
    return secondsOf(draft_.capture_timeout);
}

void AdminEventModel::setCaptureTimeout(int seconds)
{
    setSeconds(draft_.capture_timeout, seconds);
}

void AdminEventModel::setColor(Color &field, const QColor &color)
{
    Q_EMIT touched();
    const Color wanted{color.rgb() & 0xFFFFFFu};
    if (std::exchange(field, wanted) != wanted)
    {
        Q_EMIT changed();
    }
}

QColor AdminEventModel::paperColor() const
{
    return QColor::fromRgb(draft_.theme.paper.rgb);
}

void AdminEventModel::setPaperColor(const QColor &color)
{
    setColor(draft_.theme.paper, color);
}

QColor AdminEventModel::inkColor() const
{
    return QColor::fromRgb(draft_.theme.ink.rgb);
}

void AdminEventModel::setInkColor(const QColor &color)
{
    setColor(draft_.theme.ink, color);
}

QColor AdminEventModel::accentColor() const
{
    return QColor::fromRgb(draft_.theme.accent.rgb);
}

void AdminEventModel::setAccentColor(const QColor &color)
{
    setColor(draft_.theme.accent, color);
}

QString AdminEventModel::titleFont() const
{
    const auto &file = draft_.theme.title_font;
    return file.has_value() ? QString::fromStdString(file->generic_string()) : QString{};
}

void AdminEventModel::setTitleFont(const QString &file)
{
    Q_EMIT touched();
    // No file means the box's own font, which the settings say by having none.
    const auto wanted = file.isEmpty() ? std::nullopt : std::optional<std::filesystem::path>{file.toStdString()};
    if (std::exchange(draft_.theme.title_font, wanted) != wanted)
    {
        Q_EMIT changed();
    }
}

AdminSection *AdminEventModel::detailsSection()
{
    return &details_section_;
}

AdminSection *AdminEventModel::timingSection()
{
    return &timing_section_;
}

AdminSection *AdminEventModel::lookSection()
{
    return &look_section_;
}

const EventSettings &AdminEventModel::draft() const noexcept
{
    return draft_;
}

void AdminEventModel::reset(const EventSettings &saved)
{
    draft_ = saved;
    // The sessions model holds the edited list, so the draft keeps none that could be read by mistake.
    draft_.sessions.clear();
    // The date field shows the saved date again, so its old mistake is gone.
    date_problem_.reset();
    Q_EMIT changed();
}

void AdminEventModel::resetDetails(const EventSettings &saved)
{
    draft_.name = saved.name;
    draft_.date = saved.date;
    typed_date_.clear();
    // The date field shows the saved date again, so its old mistake is gone.
    if (std::exchange(date_problem_, std::nullopt).has_value())
    {
        Q_EMIT dateProblemChanged();
    }
    Q_EMIT changed();
}

void AdminEventModel::resetTimings(const EventSettings &saved)
{
    draft_.countdown = saved.countdown;
    draft_.preview_duration = saved.preview_duration;
    draft_.print_confirm_delay = saved.print_confirm_delay;
    draft_.download_duration = saved.download_duration;
    draft_.shot_preview_duration = saved.shot_preview_duration;
    draft_.next_shot_timeout = saved.next_shot_timeout;
    draft_.capture_timeout = saved.capture_timeout;
    Q_EMIT changed();
}

void AdminEventModel::resetLook(const EventSettings &saved)
{
    draft_.theme = saved.theme;
    Q_EMIT changed();
}

void AdminEventModel::setCameraValue(const std::string &id, const std::string &value)
{
    draft_.camera[id] = value;
    Q_EMIT changed();
}

void AdminEventModel::setCameraValues(std::map<std::string, std::string> values)
{
    draft_.camera = std::move(values);
    Q_EMIT changed();
}

const std::optional<SettingsProblem> &AdminEventModel::dateProblem() const noexcept
{
    return date_problem_;
}
} // namespace Pbox::Ui
