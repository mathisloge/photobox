// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/GuestViewModel.hpp"
#include <QPointer>
#include "Pbox/Ui/PreviewImageProvider.hpp"
#include "Pbox/Ui/QrImageProvider.hpp"

namespace Pbox::Ui
{
namespace
{
GuestViewModel::Screen toScreen(GuestScreen screen)
{
    switch (screen)
    {
    case GuestScreen::Idle:
        return GuestViewModel::Screen::Idle;
    case GuestScreen::Countdown:
        return GuestViewModel::Screen::Countdown;
    case GuestScreen::Capturing:
        return GuestViewModel::Screen::Capturing;
    case GuestScreen::Presentation:
        return GuestViewModel::Screen::Presentation;
    case GuestScreen::WaitingForCamera:
        return GuestViewModel::Screen::WaitingForCamera;
    case GuestScreen::ShotPreview:
        return GuestViewModel::Screen::ShotPreview;
    case GuestScreen::WaitingForPress:
        return GuestViewModel::Screen::WaitingForPress;
    case GuestScreen::Processing:
        return GuestViewModel::Screen::Processing;
    }
    return GuestViewModel::Screen::Idle;
}
} // namespace

GuestViewModel::GuestViewModel(Photobox &photobox, PreviewImageProvider &previews, QObject *parent)
    : QObject{parent}
    , photobox_{photobox}
    , dispatcher_{this}
    , sessions_{this}
    , live_view_{this}
{
    // Previews are posted before the state that names them, and queued calls
    // keep their order, so an image is always stored before QML asks for it.
    // The QML engine owns the provider and may delete it first during
    // shutdown, so a late preview finds it gone and is dropped.
    photobox_.setPreviewObserver([dispatcher = dispatcher_, provider = QPointer{&previews}](Preview preview) {
        dispatcher.post([provider, preview = std::move(preview)]() mutable {
            if (provider != nullptr)
            {
                provider->store(preview.capture_id, std::move(preview.image));
            }
        });
    });
    photobox_.addObserver([this, dispatcher = dispatcher_](const GuestState &state) {
        dispatcher.post([this, state] { apply(state); });
    });
}

GuestViewModel::Screen GuestViewModel::screen() const
{
    return screen_;
}

int GuestViewModel::countdown() const
{
    return countdown_;
}

SessionListModel *GuestViewModel::sessions()
{
    return &sessions_;
}

QString GuestViewModel::previewSource() const
{
    return preview_source_;
}

LiveViewBridge *GuestViewModel::liveView()
{
    return &live_view_;
}

bool GuestViewModel::cameraReady() const
{
    return camera_ready_;
}

void GuestViewModel::startSession(const QString &session_id)
{
    photobox_.startSession(session_id.toStdString());
}

void GuestViewModel::press()
{
    photobox_.press();
}

int GuestViewModel::shot() const
{
    return shot_;
}

int GuestViewModel::shots() const
{
    return shots_;
}

bool GuestViewModel::printOffered() const
{
    return print_offered_;
}

int GuestViewModel::copies() const
{
    return copies_;
}

int GuestViewModel::maxCopies() const
{
    return max_copies_;
}

bool GuestViewModel::printSent() const
{
    return print_sent_;
}

int GuestViewModel::printConfirmMs() const
{
    return print_confirm_ms_;
}

bool GuestViewModel::phoneOffered() const
{
    return phone_offered_;
}

QString GuestViewModel::wifiQrSource() const
{
    return wifi_qr_source_;
}

QString GuestViewModel::downloadQrSource() const
{
    return download_qr_source_;
}

QString GuestViewModel::downloadUrl() const
{
    return download_url_;
}

bool GuestViewModel::paused() const
{
    return paused_;
}

QString GuestViewModel::eventName() const
{
    return QString::fromStdString(look_.event_name);
}

QColor GuestViewModel::paperColor() const
{
    return QColor::fromRgb(look_.paper_rgb);
}

QColor GuestViewModel::inkColor() const
{
    return QColor::fromRgb(look_.ink_rgb);
}

QColor GuestViewModel::accentColor() const
{
    return QColor::fromRgb(look_.accent_rgb);
}

QUrl GuestViewModel::titleFont() const
{
    return look_.title_font.empty() ? QUrl{} : QUrl::fromLocalFile(QString::fromStdString(look_.title_font));
}

bool GuestViewModel::anyBuzzer() const
{
    return any_buzzer_;
}

void GuestViewModel::apply(const GuestState &state)
{
    sessions_.setSessions(state.sessions);
    if (state.look != look_)
    {
        look_ = state.look;
        Q_EMIT lookChanged();
    }
    const bool any_buzzer = std::ranges::any_of(state.sessions, &SessionDescription::has_buzzer);
    if (std::exchange(any_buzzer_, any_buzzer) != any_buzzer)
    {
        Q_EMIT anyBuzzerChanged();
    }

    if (const auto screen = toScreen(state.screen); screen != screen_)
    {
        screen_ = screen;
        Q_EMIT screenChanged();
    }
    if (state.session.countdown_remaining != countdown_)
    {
        countdown_ = state.session.countdown_remaining;
        Q_EMIT countdownChanged();
    }
    const auto source = state.session.preview_id.has_value()
                            ? QStringLiteral("image://%1/%2")
                                  .arg(QLatin1StringView{PreviewImageProvider::kProviderId})
                                  .arg(*state.session.preview_id)
                            : QString{};
    if (source != preview_source_)
    {
        preview_source_ = source;
        Q_EMIT previewSourceChanged();
    }
    if (const bool ready = state.camera_health == DeviceHealth::Ok; ready != camera_ready_)
    {
        camera_ready_ = ready;
        Q_EMIT cameraReadyChanged();
    }
    if (state.session.shot != shot_)
    {
        shot_ = state.session.shot;
        Q_EMIT shotChanged();
    }
    if (state.session.shots != shots_)
    {
        shots_ = state.session.shots;
        Q_EMIT shotsChanged();
    }
    applyPrintOffer(state.session.print.value_or(PrintOffer{.max_copies = 0}), state.session.print.has_value());
    applyPhoneOffer(state.phone);
    if (state.paused != paused_)
    {
        paused_ = state.paused;
        Q_EMIT pausedChanged();
    }
}

void GuestViewModel::applyPhoneOffer(const std::optional<PhoneOffer> &offer)
{
    const auto url = offer.has_value() ? QString::fromStdString(offer->download_url) : QString{};
    QString wifi_source;
    if (offer.has_value() and not offer->wifi_join.empty())
    {
        wifi_source = QrImageProvider::source(QString::fromStdString(offer->wifi_join));
    }
    const auto download_source = url.isEmpty() ? QString{} : QrImageProvider::source(url);
    if (offer.has_value() != phone_offered_)
    {
        phone_offered_ = offer.has_value();
        Q_EMIT phoneOfferedChanged();
    }
    if (wifi_source != wifi_qr_source_)
    {
        wifi_qr_source_ = wifi_source;
        Q_EMIT wifiQrSourceChanged();
    }
    if (download_source != download_qr_source_)
    {
        download_qr_source_ = download_source;
        Q_EMIT downloadQrSourceChanged();
    }
    if (url != download_url_)
    {
        download_url_ = url;
        Q_EMIT downloadUrlChanged();
    }
}

void GuestViewModel::applyPrintOffer(const PrintOffer &offer, bool offered)
{
    if (offered != print_offered_)
    {
        print_offered_ = offered;
        Q_EMIT printOfferedChanged();
    }
    if (offer.copies != copies_)
    {
        copies_ = offer.copies;
        Q_EMIT copiesChanged();
    }
    if (offer.max_copies != max_copies_)
    {
        max_copies_ = offer.max_copies;
        Q_EMIT maxCopiesChanged();
    }
    if (offer.sent != print_sent_)
    {
        print_sent_ = offer.sent;
        Q_EMIT printSentChanged();
    }
    if (const auto confirm_ms = static_cast<int>(offer.confirm_delay.count()); confirm_ms != print_confirm_ms_)
    {
        print_confirm_ms_ = confirm_ms;
        Q_EMIT printConfirmMsChanged();
    }
}
} // namespace Pbox::Ui
