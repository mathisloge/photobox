// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QColor>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <optional>
#include <vector>
#include <Pbox/Core/Photobox.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include "GuiDispatcher.hpp"
#include "LiveViewBridge.hpp"
#include "SessionListModel.hpp"

namespace Pbox::Ui
{
class PreviewImageProvider;

/**
 * Everything the guest screens show, as QML properties.
 *
 * It mirrors the core's GuestState on the GUI thread and forwards button
 * presses to the core. It holds no behaviour of its own. Shut the Photobox and
 * the camera down before destroying this view model, because both call into
 * it. The preview provider may go away first, because the QML engine owns it.
 */
class GuestViewModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by Backend")
    Q_PROPERTY(Screen screen READ screen NOTIFY screenChanged FINAL)
    Q_PROPERTY(int countdown READ countdown NOTIFY countdownChanged FINAL)
    Q_PROPERTY(Pbox::Ui::SessionListModel *sessions READ sessions CONSTANT FINAL)
    Q_PROPERTY(QString previewSource READ previewSource NOTIFY previewSourceChanged FINAL)
    Q_PROPERTY(Pbox::Ui::LiveViewBridge *liveView READ liveView CONSTANT FINAL)
    /// True while the camera can take photos. Guests cannot start a session without it.
    Q_PROPERTY(bool cameraReady READ cameraReady NOTIFY cameraReadyChanged FINAL)
    /// The photo being taken, counted from 1. 0 while idle.
    Q_PROPERTY(int shot READ shot NOTIFY shotChanged FINAL)
    /// How many photos the running session takes. 0 while idle.
    Q_PROPERTY(int shots READ shots NOTIFY shotsChanged FINAL)
    /// True while the presentation shows a print offer, also after its copies went to the printer.
    Q_PROPERTY(bool printOffered READ printOffered NOTIFY printOfferedChanged FINAL)
    Q_PROPERTY(int copies READ copies NOTIFY copiesChanged FINAL)
    Q_PROPERTY(int maxCopies READ maxCopies NOTIFY maxCopiesChanged FINAL)
    Q_PROPERTY(bool printSent READ printSent NOTIFY printSentChanged FINAL)
    /// How long after the last added copy the copies print. The screen runs its own timer from it.
    Q_PROPERTY(int printConfirmMs READ printConfirmMs NOTIFY printConfirmMsChanged FINAL)
    /// True while the presented session's photos can be downloaded to a phone.
    Q_PROPERTY(bool phoneOffered READ phoneOffered NOTIFY phoneOfferedChanged FINAL)
    /// The image of the Wi-Fi join code. Empty without Wi-Fi. It holds the password, so it is never logged.
    Q_PROPERTY(QString wifiQrSource READ wifiQrSource NOTIFY wifiQrSourceChanged FINAL)
    /// The image of the code that opens the session's page.
    Q_PROPERTY(QString downloadQrSource READ downloadQrSource NOTIFY downloadQrSourceChanged FINAL)
    /// The page's link as text, for phones that cannot scan.
    Q_PROPERTY(QString downloadUrl READ downloadUrl NOTIFY downloadUrlChanged FINAL)
    /// True while the box changes its devices. Sessions cannot start then.
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged FINAL)
    /// The event's name and look, so the screens can be re-themed per event.
    Q_PROPERTY(QString eventName READ eventName NOTIFY lookChanged FINAL)
    Q_PROPERTY(QColor paperColor READ paperColor NOTIFY lookChanged FINAL)
    Q_PROPERTY(QColor inkColor READ inkColor NOTIFY lookChanged FINAL)
    Q_PROPERTY(QColor accentColor READ accentColor NOTIFY lookChanged FINAL)
    /// The event's own font, or empty for the box's own.
    Q_PROPERTY(QUrl titleFont READ titleFont NOTIFY lookChanged FINAL)
    /// Whether a buzzer on the box starts a session, so guests can be told about it.
    Q_PROPERTY(bool anyBuzzer READ anyBuzzer NOTIFY anyBuzzerChanged FINAL)
    /// Whether the session on the screen has its own buzzer. Another session's buzzer would end this one.
    Q_PROPERTY(bool sessionBuzzer READ sessionBuzzer NOTIFY sessionBuzzerChanged FINAL)
    /// The images of the last presented photos, newest last. The idle screen lays them on its table.
    Q_PROPERTY(QStringList recentShots READ recentShots NOTIFY recentShotsChanged FINAL)
    /// The images of the running session's photos so far.
    Q_PROPERTY(QStringList stackedShots READ stackedShots NOTIFY stackedShotsChanged FINAL)
    /// Where each photo of a collage goes, as maps of x, y, width and height in fractions of the collage.
    Q_PROPERTY(QVariantList slotBoxes READ slotBoxes NOTIFY slotBoxesChanged FINAL)
    /// The collage's width over its height. 0 for a session without slots.
    Q_PROPERTY(double collageAspect READ collageAspect NOTIFY collageAspectChanged FINAL)
    /// How long the presentation stays from when nextRoundRevision last changed. The screen runs its own timer from it.
    Q_PROPERTY(int nextRoundMs READ nextRoundMs NOTIFY nextRoundMsChanged FINAL)
    /// Changes each time the presentation's time starts over, which may be with the same nextRoundMs.
    Q_PROPERTY(int nextRoundRevision READ nextRoundRevision NOTIFY nextRoundRevisionChanged FINAL)
    /// True while the storage runs low or photos are not saved. Guests are asked to tell the staff.
    Q_PROPERTY(bool spaceWarning READ spaceWarning NOTIFY spaceWarningChanged FINAL)
    /// The free space in decimal gigabytes, rounded down to 0.1. -1 when it is not known.
    Q_PROPERTY(double freeGigabytes READ freeGigabytes NOTIFY spaceWarningChanged FINAL)
    /// True while the newest photo could not be saved.
    Q_PROPERTY(bool savesFailing READ savesFailing NOTIFY spaceWarningChanged FINAL)
    /// What the devices ask guests to tell the staff, most important first, as maps of id and the finished text.
    Q_PROPERTY(QVariantList warnings READ warnings NOTIFY warningsChanged FINAL)

  public:
    enum class Screen
    {
        Idle,
        Countdown,
        Capturing,
        Presentation,
        WaitingForCamera,
        ShotPreview,
        WaitingForPress,
        Processing,
    };
    Q_ENUM(Screen)

    GuestViewModel(Photobox &photobox, PreviewImageProvider &previews, QObject *parent = nullptr);

    Screen screen() const;
    int countdown() const;
    SessionListModel *sessions();
    QString previewSource() const;
    LiveViewBridge *liveView();
    bool cameraReady() const;

    Q_INVOKABLE void startSession(const QString &session_id);
    /// A tap while a session runs, for example for the next photo of a collage.
    Q_INVOKABLE void press();
    int shot() const;
    int shots() const;
    bool printOffered() const;
    int copies() const;
    int maxCopies() const;
    bool printSent() const;
    int printConfirmMs() const;
    bool phoneOffered() const;
    QString wifiQrSource() const;
    QString downloadQrSource() const;
    QString downloadUrl() const;
    bool paused() const;
    QString eventName() const;
    QColor paperColor() const;
    QColor inkColor() const;
    QColor accentColor() const;
    QUrl titleFont() const;
    bool anyBuzzer() const;
    bool sessionBuzzer() const;
    QStringList recentShots() const;
    QStringList stackedShots() const;
    QVariantList slotBoxes() const;
    double collageAspect() const;
    int nextRoundMs() const;
    int nextRoundRevision() const;
    bool spaceWarning() const;
    double freeGigabytes() const;
    bool savesFailing() const;
    QVariantList warnings() const;

  Q_SIGNALS:
    void screenChanged();
    void lookChanged();
    void anyBuzzerChanged();
    void sessionBuzzerChanged();
    void recentShotsChanged();
    void stackedShotsChanged();
    void slotBoxesChanged();
    void collageAspectChanged();
    void nextRoundMsChanged();
    void nextRoundRevisionChanged();
    void countdownChanged();
    void previewSourceChanged();
    void cameraReadyChanged();
    void shotChanged();
    void shotsChanged();
    void printOfferedChanged();
    void copiesChanged();
    void maxCopiesChanged();
    void printSentChanged();
    void printConfirmMsChanged();
    void phoneOfferedChanged();
    void wifiQrSourceChanged();
    void downloadQrSourceChanged();
    void downloadUrlChanged();
    void pausedChanged();
    void spaceWarningChanged();
    void warningsChanged();

  private:
    void apply(const GuestState &state);
    void applyStoryboard(const GuestState &state);
    void applyPrintOffer(const PrintOffer &offer, bool offered);
    void applyPhoneOffer(const std::optional<PhoneOffer> &offer);

    Photobox &photobox_;
    // The QML engine owns the provider and may delete it first during shutdown.
    QPointer<PreviewImageProvider> previews_;
    GuiDispatcher dispatcher_;
    SessionListModel sessions_;
    LiveViewBridge live_view_;
    Screen screen_{Screen::Idle};
    int countdown_{0};
    QString preview_source_;
    bool camera_ready_{false};
    int shot_{0};
    int shots_{0};
    bool print_offered_{false};
    int copies_{0};
    int max_copies_{0};
    bool print_sent_{false};
    int print_confirm_ms_{0};
    bool phone_offered_{false};
    QString wifi_qr_source_;
    QString download_qr_source_;
    QString download_url_;
    bool paused_{false};
    GuestLook look_;
    bool any_buzzer_{false};
    bool session_buzzer_{false};
    QStringList recent_shots_;
    QStringList stacked_shots_;
    std::vector<SlotBox> slot_boxes_;
    double collage_aspect_{0.0};
    int next_round_ms_{0};
    int next_round_revision_{0};
    std::optional<SpaceWarning> space_warning_;
    std::vector<GuestWarning> warnings_;
};
} // namespace Pbox::Ui
