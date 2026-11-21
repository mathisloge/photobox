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
#include "AdminSection.hpp"
#include "EventPartSection.hpp"

namespace Pbox::Ui
{
/**
 * A copy of the event's own fields for the admin to edit.
 *
 * Nothing here is saved. Each of its three sections saves its own part of
 * draft(): the name and date, the timings, and the look. AdminViewModel::apply()
 * still takes the whole draft together with the sessions, and reset() brings
 * back what was saved. Durations are whole seconds. Lives on the GUI thread.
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
    /// What the Event page saves and discards: the name and the date. A date that does not parse stops its save.
    Q_PROPERTY(Pbox::Ui::AdminSection *detailsSection READ detailsSection CONSTANT FINAL)
    /// What the Ablauf page saves and discards: the seven timings.
    Q_PROPERTY(Pbox::Ui::AdminSection *timingSection READ timingSection CONSTANT FINAL)
    /// What the Aussehen page saves and discards: the colours and the title font.
    Q_PROPERTY(Pbox::Ui::AdminSection *lookSection READ lookSection CONSTANT FINAL)

  public:
    /**
     * @param host The menu that saves the sections. It may still be under construction.
     * @param parent The usual QObject parent.
     */
    explicit AdminEventModel(SectionHost &host, QObject *parent = nullptr);
    AdminEventModel(const AdminEventModel &) = delete;
    AdminEventModel &operator=(const AdminEventModel &) = delete;
    AdminEventModel(AdminEventModel &&) = delete;
    AdminEventModel &operator=(AdminEventModel &&) = delete;
    ~AdminEventModel() override = default;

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
    AdminSection *detailsSection();
    AdminSection *timingSection();
    AdminSection *lookSection();

    /// The event as edited, without its sessions, which have a model of their own.
    const EventSettings &draft() const noexcept;
    /// Brings back what was saved, and a half typed date goes with it.
    void reset(const EventSettings &saved);
    /// Brings back the saved name and date, and a half typed date goes with them. The rest of the draft stays.
    void resetDetails(const EventSettings &saved);
    /// Brings back the saved timings and leaves the rest of the draft alone.
    void resetTimings(const EventSettings &saved);
    /// Brings back the saved colours and title font and leaves the rest of the draft alone.
    void resetLook(const EventSettings &saved);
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
    // After the draft they read.
    EventPartSection details_section_;
    EventPartSection timing_section_;
    EventPartSection look_section_;
};
} // namespace Pbox::Ui
