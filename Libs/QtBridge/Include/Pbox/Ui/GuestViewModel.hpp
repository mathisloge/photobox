// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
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

  Q_SIGNALS:
    void screenChanged();
    void countdownChanged();
    void previewSourceChanged();
    void cameraReadyChanged();
    void shotChanged();
    void shotsChanged();

  private:
    void apply(const GuestState &state);

    Photobox &photobox_;
    GuiDispatcher dispatcher_;
    SessionListModel sessions_;
    LiveViewBridge live_view_;
    Screen screen_{Screen::Idle};
    int countdown_{0};
    QString preview_source_;
    bool camera_ready_{false};
    int shot_{0};
    int shots_{0};
};
} // namespace Pbox::Ui
