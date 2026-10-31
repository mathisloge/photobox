// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QPointer>
#include <QVideoSink>
#include <mutex>
#include <optional>
#include <Pbox/Core/Camera.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include "GuiDispatcher.hpp"

namespace Pbox::Ui
{
/**
 * Shows camera live view frames in a QML VideoOutput.
 *
 * Frames come from camera threads faster than the screen may draw them. Only
 * the newest one is kept, an older one goes straight back to its pool, so a
 * slow GUI never piles up frames.
 */
class LiveViewBridge : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by GuestViewModel")
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged FINAL)

  public:
    explicit LiveViewBridge(QObject *parent = nullptr);

    QVideoSink *videoSink() const;
    void setVideoSink(QVideoSink *sink);

    /**
     * The callable to hand to Camera::setLiveViewSink.
     *
     * The callable refers to this bridge. Clearing the camera's sink is not
     * enough, because a camera may switch sinks later on its own thread. Shut
     * the camera down before destroying this bridge.
     */
    LiveViewSink sink();

    /// For tests: whether a frame is waiting for the GUI thread.
    bool hasPendingFrame() const;

  Q_SIGNALS:
    void videoSinkChanged();

  private:
    void receive(PooledFrame frame);
    void deliver();

    GuiDispatcher dispatcher_;
    QPointer<QVideoSink> video_sink_;
    mutable std::mutex mutex_;
    std::optional<PooledFrame> pending_;
};
} // namespace Pbox::Ui
