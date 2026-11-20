// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/FakeCamera.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <utility>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Imaging/TestPattern.hpp>

namespace Pbox
{
namespace
{
// A plausible Canon-like set, so the admin pages have something real to show in developer mode.
std::vector<CameraSetting> initialSettings()
{
    return {
        {.id = "focusmode",
         .label = "Focus Mode",
         .value = "One Shot",
         .choices = {"AI Focus", "One Shot", "AI Servo", "Manual"}},
        {.id = "iso", .label = "ISO Speed", .value = "Auto", .choices = {"Auto", "100", "200", "400", "800", "1600"}},
        {.id = "aperture", .label = "Aperture", .value = "5.6", .choices = {"4", "5.6", "8", "11"}},
        {.id = "shutterspeed",
         .label = "Shutter Speed",
         .value = "1/125",
         .choices = {"1/30", "1/60", "1/125", "1/250"}},
        {.id = "exposurecompensation",
         .label = "Exposure Compensation",
         .value = "0",
         .choices = {"-1", "-0.5", "0", "0.5", "1"}},
        {.id = "autofocus", .label = "Autofocus", .kind = SettingKind::Action, .value = {}, .choices = {}},
    };
}

void apply(std::vector<CameraSetting> &settings, const std::string &id, const std::string &value)
{
    const auto it = std::ranges::find(settings, id, &CameraSetting::id);
    if (it == settings.end() or it->kind != SettingKind::Choice)
    {
        throw std::invalid_argument{"The fake camera has no setting '" + id + "'"};
    }
    if (std::ranges::find(it->choices, value) == it->choices.end())
    {
        throw std::invalid_argument{"'" + value + "' is not a choice of '" + id + "'"};
    }
    it->value = value;
}
} // namespace

FakeCamera::FakeCamera(Runtime runtime, FakeCameraOptions options)
    : runtime_{runtime}
    , options_{options}
    , pool_{options.live_view_size, options.live_view_buffers}
    , settings_{initialSettings()}
    , next_frame_{runtime.core.now() + options.frame_interval}
{
    scheduleNextFrame();
}

FakeCamera::~FakeCamera()
{
    if (not shut_down_)
    {
        std::fputs("FakeCamera destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

ShutdownSender FakeCamera::shutdown()
{
    scope_.request_stop();
    return scope_.on_empty() | stdexec::then([this]() noexcept { shut_down_ = true; });
}

CaptureSender FakeCamera::capture()
{
    const auto seed = ++capture_counter_;
    return stdexec::schedule(runtime_.workers) | stdexec::then([size = options_.capture_size, seed] {
               return CameraPhoto{.jpeg = encodeJpeg(makeTestPattern(size, seed).view())};
           });
}

void FakeCamera::setLiveViewSink(LiveViewSink sink)
{
    scope_.spawn(stdexec::schedule(runtime_.core) |
                 stdexec::then([this, sink = std::move(sink)]() mutable noexcept { sink_ = std::move(sink); }));
}

void FakeCamera::setHealthObserver(HealthObserver observer)
{
    if (observer)
    {
        observer(DeviceHealth::Ok);
    }
}

SettingsSender FakeCamera::readSettings()
{
    return stdexec::schedule(runtime_.core) | stdexec::then([this] { return settings_; });
}

DoneSender FakeCamera::applySetting(std::string id, std::string value)
{
    return stdexec::schedule(runtime_.core) |
           stdexec::then([this, id = std::move(id), value = std::move(value)] { apply(settings_, id, value); });
}

DoneSender FakeCamera::focusNow()
{
    return stdexec::schedule(runtime_.core);
}

void FakeCamera::setKeepPhotosOnCamera(bool keep)
{
    keep_photos_ = keep;
}

PhotoKeeping FakeCamera::photoKeeping() const
{
    return keep_photos_ ? PhotoKeeping::OnCard : PhotoKeeping::Off;
}

void FakeCamera::setDesiredSettings(std::map<std::string, std::string> settings)
{
    scope_.spawn(stdexec::schedule(runtime_.core) | stdexec::then([this, settings = std::move(settings)]() noexcept {
                     for (const auto &[id, value] : settings)
                     {
                         // Like a real camera, entries this one cannot take are skipped.
                         try
                         {
                             apply(settings_, id, value);
                         }
                         catch (const std::invalid_argument &)
                         {}
                     }
                 }));
}

void FakeCamera::scheduleNextFrame()
{
    // Deadlines advance by a fixed step, so the time spent drawing does not
    // stretch the interval. A core that fell behind skips the missed slots
    // instead of sending a burst of stale frames.
    const auto deadline = std::max(next_frame_, runtime_.core.now());
    next_frame_ = deadline + options_.frame_interval;
    scope_.spawn(runtime_.core.schedule_at(deadline) | stdexec::then([this]() noexcept {
                     // Frames are only drawn while someone is watching and a pool buffer is free.
                     auto frame = sink_ ? pool_.acquire(options_.live_view_size) : std::nullopt;
                     if (frame.has_value())
                     {
                         drawAndDeliver(std::move(*frame));
                     }
                     else
                     {
                         scheduleNextFrame();
                     }
                 }));
}

void FakeCamera::drawAndDeliver(PooledFrame frame)
{
    // Drawing happens on the workers to keep the core responsive.
    scope_.spawn(stdexec::schedule(runtime_.workers) |
                 stdexec::then([seed = frame_counter_++, frame = std::move(frame)]() mutable noexcept {
                     drawTestPattern(frame.rgba(), frame.size(), seed);
                     return std::move(frame);
                 }) |
                 stdexec::continues_on(runtime_.core) | stdexec::then([this](PooledFrame drawn) noexcept {
                     deliver(std::move(drawn));
                     scheduleNextFrame();
                 }));
}

void FakeCamera::deliver(PooledFrame frame)
{
    if (not sink_)
    {
        return;
    }
    // A sink that replaces or clears itself does so through setLiveViewSink,
    // which runs as a later core step, so calling it directly is safe.
    sink_(std::move(frame));
}
} // namespace Pbox
