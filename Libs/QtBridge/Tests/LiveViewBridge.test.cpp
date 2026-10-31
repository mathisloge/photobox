// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCoreApplication>
#include <QVideoFrame>
#include <QVideoSink>
#include <thread>
#include <Pbox/Imaging/FramePool.hpp>
#include <Pbox/Imaging/TestPattern.hpp>
#include <Pbox/Ui/LiveViewBridge.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
Pbox::PooledFrame tagged(Pbox::FramePool &pool, std::uint8_t tag)
{
    auto frame = *pool.acquire({4, 4});
    std::ranges::fill(frame.rgba(), tag);
    return frame;
}
} // namespace

TEST_CASE("bursts of frames keep only the newest", "[liveview]")
{
    Pbox::FramePool pool{{4, 4}, 4};
    Pbox::Ui::LiveViewBridge bridge;
    QVideoSink video_sink;
    bridge.setVideoSink(&video_sink);
    int delivered{0};
    QVideoFrame last;
    QObject::connect(&video_sink, &QVideoSink::videoFrameChanged, [&](const QVideoFrame &frame) {
        ++delivered;
        last = frame;
    });

    auto sink = bridge.sink();
    const std::uint8_t *last_pushed{nullptr};
    // The GUI thread does not run while the producer pushes, so every frame
    // after the first replaces the pending one and returns an older frame to
    // the pool. Four buffers are plenty for that.
    std::thread producer{[&] {
        for (int i = 1; i <= 100; ++i)
        {
            auto frame = tagged(pool, static_cast<std::uint8_t>(i));
            last_pushed = frame.rgba().data();
            sink(std::move(frame));
        }
    }};
    producer.join();
    QCoreApplication::processEvents();

    REQUIRE(delivered == 1);
    REQUIRE(last.map(QVideoFrame::ReadOnly));
    REQUIRE(last.bits(0)[0] == 100);
    // The video frame shows the pool buffer itself, not a copy of it.
    REQUIRE(last.bits(0) == last_pushed);
    last.unmap();

    last = {};
    video_sink.setVideoFrame({});
    REQUIRE(pool.available() == 4);
}

TEST_CASE("no video sink means frames are dropped", "[liveview]")
{
    Pbox::FramePool pool{{4, 4}, 2};
    Pbox::Ui::LiveViewBridge bridge;
    auto sink = bridge.sink();
    sink(tagged(pool, 1));
    sink(tagged(pool, 2));
    QCoreApplication::processEvents();
    REQUIRE_FALSE(bridge.hasPendingFrame());
    REQUIRE(pool.available() == 2);
}
