// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QColor>
#include <QObject>
#include <QString>
#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <Pbox/Settings/Settings.hpp>
#include <Pbox/Settings/Validation.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/**
 * A copy of the event's own fields for the admin to edit.
 *
 * Nothing here is saved. AdminViewModel::apply() takes draft() together with
 * the sessions, and reset() brings back what was saved. Durations are whole
 * seconds. Lives on the GUI thread.
 */
class AdminEventModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminViewModel")
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed FINAL)
    /// A date like 2026-11-14 or empty. A half typed one stays here, and nothing applies while it stands.
    Q_PROPERTY(QString date READ date WRITE setDate NOTIFY changed FINAL)
    Q_PROPERTY(int countdown READ countdown WRITE setCountdown NOTIFY changed FINAL)
    Q_PROPERTY(int previewDuration READ previewDuration WRITE setPreviewDuration NOTIFY changed FINAL)
    Q_PROPERTY(int printConfirmDelay READ printConfirmDelay WRITE setPrintConfirmDelay NOTIFY changed FINAL)
    /// How long the result stays at least while guests can download it.
    Q_PROPERTY(int downloadDuration READ downloadDuration WRITE setDownloadDuration NOTIFY changed FINAL)
    /// How long each collage photo stays big before the next one.
    Q_PROPERTY(int shotPreviewDuration READ shotPreviewDuration WRITE setShotPreviewDuration NOTIFY changed FINAL)
    /// How long a manual collage waits for the next press before it ends.
    Q_PROPERTY(int nextShotTimeout READ nextShotTimeout WRITE setNextShotTimeout NOTIFY changed FINAL)
    /// How long a shot waits for the camera's photo before it fails.
    Q_PROPERTY(int captureTimeout READ captureTimeout WRITE setCaptureTimeout NOTIFY changed FINAL)
    Q_PROPERTY(QColor paperColor READ paperColor WRITE setPaperColor NOTIFY changed FINAL)
    Q_PROPERTY(QColor inkColor READ inkColor WRITE setInkColor NOTIFY changed FINAL)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY changed FINAL)
    /// The font file for the event's name, relative to the event folder, or empty for the box's own.
    Q_PROPERTY(QString titleFont READ titleFont WRITE setTitleFont NOTIFY changed FINAL)

  public:
    using QObject::QObject;

    QString name() const;
    void setName(const QString &name);
    QString date() const;
    void setDate(const QString &date);
    int countdown() const;
    void setCountdown(int seconds);
    int previewDuration() const;
    void setPreviewDuration(int seconds);
    int printConfirmDelay() const;
    void setPrintConfirmDelay(int seconds);
    int downloadDuration() const;
    void setDownloadDuration(int seconds);
    int shotPreviewDuration() const;
    void setShotPreviewDuration(int seconds);
    int nextShotTimeout() const;
    void setNextShotTimeout(int seconds);
    int captureTimeout() const;
    void setCaptureTimeout(int seconds);
    QColor paperColor() const;
    void setPaperColor(const QColor &color);
    QColor inkColor() const;
    void setInkColor(const QColor &color);
    QColor accentColor() const;
    void setAccentColor(const QColor &color);
    QString titleFont() const;
    void setTitleFont(const QString &file);

    /// The event as edited, without its sessions, which have a model of their own.
    const EventSettings &draft() const noexcept;
    /// Brings back what was saved, and a half typed date goes with it.
    void reset(const EventSettings &saved);
    /// A value the camera took joins the draft, so the next apply keeps it.
    void setCameraValue(const std::string &id, const std::string &value);
    /// The camera was put back, so the draft holds what is saved again.
    void setCameraValues(std::map<std::string, std::string> values);
    /// What is wrong with a date that does not parse.
    const std::optional<SettingsProblem> &dateProblem() const noexcept;

    /// A date in the one form the field shows, or nothing. Qt alone would also take "2026/11/14".
    static std::optional<std::chrono::year_month_day> parseDate(const QString &text);
    static SettingsProblem wrongDate();
    /// A date as the field shows it, or empty.
    static QString dateText(const std::optional<std::chrono::year_month_day> &date);

  Q_SIGNALS:
    void changed();
    /// The admin did something, which keeps the menu open.
    void touched();
    /// A date started or stopped being wrong.
    void dateProblemChanged();

  private:
    void setSeconds(std::chrono::seconds &field, int seconds);
    void setColor(Color &field, const QColor &color);

    EventSettings draft_;
    // Kept apart, so nothing is applied while it stands.
    std::optional<SettingsProblem> date_problem_ = std::nullopt;
    // What was typed into the date field while it does not parse.
    QString typed_date_;
};
} // namespace Pbox::Ui
