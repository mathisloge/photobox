// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/LiveViewBridge.hpp"
#include <QAbstractVideoBuffer>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <memory>

namespace Pbox::Ui
{
namespace
{
// Lets a QVideoFrame show a pool frame without copying it. The frame goes back
// to its pool when Qt releases the video frame.
class PooledVideoBuffer final : public QAbstractVideoBuffer
{
  public:
    explicit PooledVideoBuffer(PooledFrame frame)
        : frame_{std::move(frame)}
    {}

    MapData map(QVideoFrame::MapMode /*mode*/) override
    {
        MapData data;
        data.planeCount = 1;
        data.bytesPerLine[0] = frame_.size().width * 4;
        data.data[0] = frame_.rgba().data();
        data.dataSize[0] = static_cast<int>(frame_.rgba().size());
        return data;
    }

    QVideoFrameFormat format() const override
    {
        return QVideoFrameFormat{QSize{frame_.size().width, frame_.size().height}, QVideoFrameFormat::Format_RGBA8888};
    }

  private:
    PooledFrame frame_;
};
} // namespace

LiveViewBridge::LiveViewBridge(QObject *parent)
    : QObject{parent}
    , dispatcher_{this}
{}

QVideoSink *LiveViewBridge::videoSink() const
{
    return video_sink_;
}

void LiveViewBridge::setVideoSink(QVideoSink *sink)
{
    if (video_sink_ == sink)
    {
        return;
    }
    video_sink_ = sink;
    Q_EMIT videoSinkChanged();
}

LiveViewSink LiveViewBridge::sink()
{
    return [this](PooledFrame frame) { receive(std::move(frame)); };
}

bool LiveViewBridge::hasPendingFrame() const
{
    const std::scoped_lock lock{mutex_};
    return pending_.has_value();
}

void LiveViewBridge::receive(PooledFrame frame)
{
    std::optional<PooledFrame> replaced;
    bool was_empty{false};
    {
        const std::scoped_lock lock{mutex_};
        was_empty = not pending_.has_value();
        replaced = std::exchange(pending_, std::move(frame));
    }
    // Only the first frame of a burst schedules a delivery. Later ones just
    // replace it, and the replaced frame returns to its pool outside the lock.
    if (was_empty)
    {
        dispatcher_.post([this] { deliver(); });
    }
}

void LiveViewBridge::deliver()
{
    std::optional<PooledFrame> frame;
    {
        const std::scoped_lock lock{mutex_};
        frame = std::exchange(pending_, std::nullopt);
    }
    if (not frame.has_value() or video_sink_ == nullptr)
    {
        return;
    }
    video_sink_->setVideoFrame(QVideoFrame{std::make_unique<PooledVideoBuffer>(std::move(*frame))});
}
} // namespace Pbox::Ui
