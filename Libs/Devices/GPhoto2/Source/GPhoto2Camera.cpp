// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/GPhoto2/GPhoto2Camera.hpp"
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <utility>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(gphoto2_camera);

namespace Pbox
{
namespace
{
std::string describe(const std::exception_ptr &error)
{
    try
    {
        std::rethrow_exception(error);
    }
    catch (const std::exception &exception)
    {
        return exception.what();
    }
    catch (...)
    {
        return "unknown error";
    }
}

template <class Receiver>
struct CaptureOperation;

template <class Receiver>
struct Request final : Detail::CaptureRequest
{
    explicit Request(CaptureOperation<Receiver> *operation)
        : operation{operation}
    {}

    void deliver(EncodedImage photo) noexcept override;
    void fail(std::exception_ptr error) noexcept override;
    void stop() noexcept override;

    // Valid until the request is claimed, because the operation only ends by being completed.
    CaptureOperation<Receiver> *operation;
};

template <class Receiver>
struct CaptureOperation
{
    using operation_state_concept = stdexec::operation_state_t;
    using StopToken = stdexec::stop_token_of_t<stdexec::env_of_t<Receiver>>;

    struct OnStop
    {
        CaptureOperation *self;
        void operator()() const noexcept
        {
            // Completing here could destroy this callback while it runs, so the
            // stop is completed on the core instead.
            self->camera->completeStopped(self->request);
        }
    };

    CaptureOperation(GPhoto2Camera &camera, Receiver receiver)
        : camera{&camera}
        , receiver{std::move(receiver)}
    {}

    GPhoto2Camera *camera;
    Receiver receiver;
    std::shared_ptr<Request<Receiver>> request;
    std::optional<stdexec::stop_callback_for_t<StopToken, OnStop>> on_stop;

    void start() & noexcept
    {
        auto token = stdexec::get_stop_token(stdexec::get_env(receiver));
        if (token.stop_requested())
        {
            stdexec::set_stopped(std::move(receiver));
            return;
        }
        request = std::make_shared<Request<Receiver>>(this);
        on_stop.emplace(std::move(token), OnStop{this});
        camera->enqueue(request);
    }
};

template <class Receiver>
void Request<Receiver>::deliver(EncodedImage photo) noexcept
{
    operation->on_stop.reset();
    stdexec::set_value(std::move(operation->receiver), std::move(photo));
}

template <class Receiver>
void Request<Receiver>::fail(std::exception_ptr error) noexcept
{
    operation->on_stop.reset();
    stdexec::set_error(std::move(operation->receiver), std::move(error));
}

template <class Receiver>
void Request<Receiver>::stop() noexcept
{
    operation->on_stop.reset();
    stdexec::set_stopped(std::move(operation->receiver));
}

struct GPhoto2CaptureSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = CaptureCompletions;

    GPhoto2Camera *camera;

    template <stdexec::receiver Receiver>
    CaptureOperation<Receiver> connect(Receiver receiver) const
    {
        return CaptureOperation<Receiver>{*camera, std::move(receiver)};
    }
};

void stopUnlessClaimed(Detail::CaptureRequest &request) noexcept
{
    if (request.tryClaim())
    {
        request.stop();
    }
}

auto logErrors()
{
    return stdexec::upon_error([](std::exception_ptr error) noexcept {
        LOG_ERROR(logger_gphoto2_camera(), "A camera step failed: {}", describe(error));
    });
}
} // namespace

GPhoto2Camera::GPhoto2Camera(ExecutorScheduler camera_thread,
                             Runtime runtime,
                             std::unique_ptr<GPhoto2::DeviceFactory> factory,
                             GPhoto2CameraOptions options)
    : camera_thread_{camera_thread}
    , runtime_{runtime}
    , factory_{std::move(factory)}
    , options_{options}
    , pool_{options.live_view_max, options.live_view_buffers}
{
    // Started on the camera thread, so every step of the loop resumes there.
    scope_.spawn(stdexec::starts_on(camera_thread_, run()) | logErrors());
}

GPhoto2Camera::~GPhoto2Camera()
{
    if (not shut_down_)
    {
        std::fputs("GPhoto2Camera destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

CaptureSender GPhoto2Camera::capture()
{
    return GPhoto2CaptureSender{this};
}

void GPhoto2Camera::enqueue(std::shared_ptr<Detail::CaptureRequest> request)
{
    // A camera that is shutting down will never take the photo.
    scope_.spawn(stdexec::schedule(camera_thread_) | stdexec::then([this, request]() noexcept {
                     if (stopping_)
                     {
                         stopUnlessClaimed(*request);
                         return;
                     }
                     queue_.push_back(request);
                 }) |
                 stdexec::upon_stopped([request]() noexcept { stopUnlessClaimed(*request); }));
}

void GPhoto2Camera::completeStopped(std::shared_ptr<Detail::CaptureRequest> request)
{
    // The camera thread may be stuck in a device call, so the stop is completed
    // on the core. The scope's own stop is ignored here, because completing
    // inline would end the capture inside its own stop callback.
    scope_.spawn(stdexec::write_env(stdexec::schedule(runtime_.core) |
                                        stdexec::then([request]() noexcept { stopUnlessClaimed(*request); }),
                                    stdexec::prop{stdexec::get_stop_token, stdexec::never_stop_token{}}));
}

void GPhoto2Camera::setLiveViewSink(LiveViewSink sink)
{
    scope_.spawn(stdexec::schedule(camera_thread_) |
                 stdexec::then([this, sink = std::move(sink)]() mutable noexcept { sink_ = std::move(sink); }));
}

void GPhoto2Camera::setHealthObserver(HealthObserver observer)
{
    // The observer is called under the lock, so it sees every change in order.
    const std::scoped_lock lock{health_mutex_};
    health_observer_ = std::move(observer);
    if (health_observer_)
    {
        health_observer_(health_);
    }
}

void GPhoto2Camera::setHealth(DeviceHealth health)
{
    const std::scoped_lock lock{health_mutex_};
    if (std::exchange(health_, health) != health and health_observer_)
    {
        health_observer_(health);
    }
}

exec::task<void> GPhoto2Camera::run()
{
    // Every wait below completes stopped once shutdown starts, which ends the loop.
    while (true)
    {
        if (device_ == nullptr)
        {
            co_await connect();
            continue;
        }
        while (not queue_.empty() and queue_.front()->isClaimed())
        {
            queue_.pop_front();
            busy_since_.reset();
        }
        if (not queue_.empty())
        {
            co_await captureOldest();
            continue;
        }
        if (sink_)
        {
            co_await previewOnce();
        }
        co_await camera_thread_.schedule_after(options_.live_view_interval);
    }
}

exec::task<void> GPhoto2Camera::connect()
{
    // A camera that keeps failing to open stays in Error instead of flickering
    // through Connecting on every retry. Only this thread writes the health.
    if (health_ != DeviceHealth::Error)
    {
        setHealth(DeviceHealth::Connecting);
    }
    std::exception_ptr failure;
    try
    {
        device_ = factory_->connect();
    }
    catch (...)
    {
        failure = std::current_exception();
    }
    if (failure)
    {
        LOG_ERROR(logger_gphoto2_camera(), "The camera could not be opened: {}", describe(failure));
        setHealth(DeviceHealth::Error);
        co_await camera_thread_.schedule_after(options_.reconnect_interval);
        co_return;
    }
    if (device_ == nullptr)
    {
        co_await camera_thread_.schedule_after(options_.reconnect_interval);
        co_return;
    }
    LOG_INFO(logger_gphoto2_camera(), "Connected to {}", device_->model());
    preview_failures_ = 0;
    setHealth(DeviceHealth::Ok);
}

exec::task<void> GPhoto2Camera::captureOldest()
{
    auto request = queue_.front();
    std::optional<EncodedImage> photo;
    std::exception_ptr failure;
    bool busy{false};
    try
    {
        photo = device_->capturePhoto();
    }
    catch (const GPhoto2::Error &error)
    {
        failure = std::current_exception();
        busy = error.busy();
    }
    catch (...)
    {
        failure = std::current_exception();
    }

    if (photo.has_value())
    {
        queue_.pop_front();
        busy_since_.reset();
        // A capture stopped during the device call has already completed, so its photo is dropped.
        if (request->tryClaim())
        {
            request->deliver(std::move(*photo));
        }
        co_return;
    }

    if (busy)
    {
        // The camera is still there but not ready, for example right after live
        // view or while autofocus searches. It gets a few more tries.
        const auto now = camera_thread_.now();
        if (not busy_since_.has_value())
        {
            busy_since_ = now;
        }
        if (now - *busy_since_ < options_.busy_retry_limit)
        {
            co_await camera_thread_.schedule_after(options_.busy_retry_interval);
            co_return;
        }
        LOG_WARNING(logger_gphoto2_camera(), "The camera stayed busy, the photo failed: {}", describe(failure));
        queue_.pop_front();
        busy_since_.reset();
        if (request->tryClaim())
        {
            request->fail(failure);
        }
        co_return;
    }

    // Anything else means the camera is gone. The core hears about the loss
    // before the failure, so it waits for the camera instead of giving up.
    LOG_WARNING(logger_gphoto2_camera(), "Taking a photo failed, reconnecting: {}", describe(failure));
    queue_.pop_front();
    busy_since_.reset();
    dropDevice();
    if (request->tryClaim())
    {
        request->fail(failure);
    }
}

exec::task<void> GPhoto2Camera::previewOnce()
{
    std::optional<EncodedImage> preview;
    try
    {
        preview = device_->capturePreview();
        preview_failures_ = 0;
    }
    catch (...)
    {
        LOG_DEBUG(logger_gphoto2_camera(), "A live view frame failed: {}", describe(std::current_exception()));
        if (++preview_failures_ >= options_.preview_failures_before_reconnect)
        {
            LOG_WARNING(logger_gphoto2_camera(), "Live view keeps failing, reconnecting");
            dropDevice();
        }
        co_return;
    }
    auto frame = co_await (stdexec::schedule(runtime_.workers) |
                           stdexec::then([this, &preview]() noexcept -> std::optional<PooledFrame> {
                               try
                               {
                                   return decodeJpegInto(preview->bytes(), options_.live_view_target, pool_);
                               }
                               catch (const std::exception &error)
                               {
                                   LOG_DEBUG(logger_gphoto2_camera(), "Skipping a live view frame: {}", error.what());
                                   return std::nullopt;
                               }
                           }));
    // Back on the camera thread, where the sink lives.
    if (frame.has_value() and sink_)
    {
        sink_(std::move(*frame));
    }
}

void GPhoto2Camera::dropDevice()
{
    device_.reset();
    preview_failures_ = 0;
    setHealth(DeviceHealth::Connecting);
}

void GPhoto2Camera::finishShutdown() noexcept
{
    // The loop has ended, so nothing else touches the queue or the device now.
    for (const auto &request : queue_)
    {
        stopUnlessClaimed(*request);
    }
    queue_.clear();
    device_.reset();
    shut_down_ = true;
}

SettingsSender GPhoto2Camera::readSettings()
{
    return stdexec::just_error(std::make_exception_ptr(std::logic_error{"Camera settings are not available yet"}));
}

DoneSender GPhoto2Camera::applySetting(std::string /*id*/, std::string /*value*/)
{
    return stdexec::just_error(std::make_exception_ptr(std::logic_error{"Camera settings are not available yet"}));
}

DoneSender GPhoto2Camera::focusNow()
{
    return stdexec::just_error(std::make_exception_ptr(std::logic_error{"Camera settings are not available yet"}));
}

void GPhoto2Camera::setDesiredSettings(std::map<std::string, std::string> settings)
{
    scope_.spawn(stdexec::schedule(camera_thread_) |
                 stdexec::then([this, settings = std::move(settings)]() mutable noexcept {
                     desired_settings_ = std::move(settings);
                 }));
}
} // namespace Pbox
