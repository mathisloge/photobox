// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/GPhoto2/GPhoto2Camera.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <exception>
#include <format>
#include <stdexcept>
#include <utility>
#include <Pbox/Core/Describe.hpp>
#include <Pbox/Core/Offload.hpp>
#include <Pbox/Devices/GPhoto2/SettingNames.hpp>
#include <Pbox/Imaging/Jpeg.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(gphoto2_camera);

namespace Pbox
{
namespace Detail
{
template <class Receiver>
struct Request final : CaptureRequest
{
    explicit Request(CaptureOperation<Receiver> *operation)
        : operation{operation}
    {}

    void deliver(CameraPhoto photo) noexcept override;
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

    enum Phase : std::uint8_t
    {
        Starting,
        Started,
        StoppedWhileStarting,
    };

    struct OnStop
    {
        CaptureOperation *self;
        void operator()() const noexcept
        {
            self->stopRequested();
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
    std::atomic<Phase> phase{Starting};

    void start() & noexcept
    {
        auto token = stdexec::get_stop_token(stdexec::get_env(receiver));
        if (token.stop_requested())
        {
            stdexec::set_stopped(std::move(receiver));
            return;
        }
        request = std::make_shared<Request<Receiver>>(this);
        // Once the request is handed over, the operation can complete and be
        // gone at any moment, so only these copies are used from then on.
        auto *const owner = camera;
        auto handed_over = request;
        on_stop.emplace(std::move(token), OnStop{this});
        if (phase.exchange(Started) == StoppedWhileStarting)
        {
            owner->completeStopped(std::move(handed_over));
            return;
        }
        owner->enqueue(std::move(handed_over));
    }

    void stopRequested() noexcept
    {
        // A stop that arrives while start() still runs is left to start(), which
        // completes it once it no longer touches the operation. Completing here
        // could destroy this callback while it runs, so the stop goes to the core.
        if (phase.exchange(StoppedWhileStarting) == Started)
        {
            camera->completeStopped(request);
        }
    }
};

template <class Receiver>
void Request<Receiver>::deliver(CameraPhoto photo) noexcept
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
} // namespace Detail

namespace
{
struct GPhoto2CaptureSender
{
    using sender_concept = stdexec::sender_t;
    using completion_signatures = CaptureCompletions;

    GPhoto2Camera *camera;

    template <stdexec::receiver Receiver>
    Detail::CaptureOperation<Receiver> connect(Receiver receiver) const
    {
        return Detail::CaptureOperation<Receiver>{*camera, std::move(receiver)};
    }
};

void stopUnlessClaimed(Detail::CaptureRequest &request) noexcept
{
    if (request.tryClaim())
    {
        request.stop();
    }
}

// The curated id that focusNow() drives.
constexpr std::string_view kAutofocusAction = "autofocus";
constexpr std::string_view kCaptureTargetWidget = "capturetarget";

bool containsCard(std::string_view choice)
{
    constexpr std::string_view card = "card";
    return std::ranges::search(choice, card, [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == b;
           }).begin() != choice.end();
}

void requireKnownSetting(std::string_view id)
{
    if (GPhoto2::namesFor(id).empty())
    {
        throw std::invalid_argument{std::format("'{}' is not a camera setting", id)};
    }
}

std::optional<GPhoto2::Widget> resolve(GPhoto2::Device &device, std::string_view id)
{
    // Camera makers name the same setting differently, so the first name the camera knows wins.
    for (const auto name : GPhoto2::namesFor(id))
    {
        if (auto widget = device.readWidget(name))
        {
            return widget;
        }
    }
    return std::nullopt;
}

/**
 * Runs one piece of settings work on the camera thread.
 *
 * Nesting it in the scope makes shutdown wait for it. Work that has not run
 * yet when shutdown begins completes stopped.
 */
template <class Work>
auto onCameraThread(exec::async_scope &scope, ExecutorScheduler camera_thread, Work work)
{
    return scope.nest(stdexec::starts_on(camera_thread, stdexec::just() | stdexec::then(std::move(work))));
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
    // A loop that ends with an error leaves the camera unusable, which guests
    // see as an error instead of a camera that seems to connect forever.
    scope_.spawn(stdexec::starts_on(camera_thread_, run()) |
                 stdexec::upon_error([this](std::exception_ptr error) noexcept {
                     LOG_ERROR(logger_gphoto2_camera(), "The camera loop failed: {}", describe(error));
                     setHealth(DeviceHealth::Error);
                 }));
}

GPhoto2Camera::~GPhoto2Camera()
{
    if (not shut_down_)
    {
        std::fputs("GPhoto2Camera destroyed before shutdown() completed.\n", stderr);
        std::terminate();
    }
}

ShutdownSender GPhoto2Camera::shutdown()
{
    stopping_ = true;
    scope_.request_stop();
    // The hop to the camera thread ignores the caller's stop, because a
    // shutdown that ends stopped would leave the device open. Its stopped path
    // therefore never runs. It still closes the device rather than leak it.
    return stdexec::unstoppable(scope_.on_empty() | stdexec::continues_on(camera_thread_) |
                                stdexec::then([this]() noexcept { finishShutdown(); }) |
                                stdexec::upon_stopped([this]() noexcept { finishShutdown(); }));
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
    scope_.spawn(stdexec::unstoppable(stdexec::schedule(runtime_.core) |
                                      stdexec::then([request]() noexcept { stopUnlessClaimed(*request); })));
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

stdexec::task<void> GPhoto2Camera::run()
{
    // Every wait below completes stopped once shutdown starts, which ends the loop.
    while (true)
    {
        // A shutdown may have come while a device call blocked. Then no further device call may start, and a
        // stdexec::task does not skip the next step on its own.
        if ((co_await stdexec::read_env(stdexec::get_stop_token)).stop_requested())
        {
            co_await stdexec::just_stopped();
        }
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

stdexec::task<void> GPhoto2Camera::connect()
{
    // The health only changes with the outcome. A camera that keeps failing to
    // open therefore stays in Error instead of flickering on every retry.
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
        // Retries happen every second, so only a new reason is worth an error line.
        auto reason = describe(failure);
        if (reason != last_connect_error_)
        {
            LOG_ERROR(logger_gphoto2_camera(), "The camera could not be opened: {}", reason);
            last_connect_error_ = std::move(reason);
        }
        setHealth(DeviceHealth::Error);
        co_await camera_thread_.schedule_after(options_.reconnect_interval);
        co_return;
    }
    if (device_ == nullptr)
    {
        // A camera that comes back with the same problem deserves a new error line.
        last_connect_error_.clear();
        setHealth(DeviceHealth::Connecting);
        co_await camera_thread_.schedule_after(options_.reconnect_interval);
        co_return;
    }
    LOG_INFO(logger_gphoto2_camera(), "Connected to {}", device_->model());
    last_connect_error_.clear();
    preview_failures_ = 0;
    // Applied before reporting Ok, so the first photo already uses the event's settings.
    applyDesiredSettings();
    applyPhotoKeeping();
    setHealth(DeviceHealth::Ok);
}

stdexec::task<void> GPhoto2Camera::captureOldest()
{
    auto request = queue_.front();
    std::optional<CameraPhoto> photo;
    std::exception_ptr failure;
    bool busy{false};
    bool lost{false};
    try
    {
        photo = device_->capturePhoto();
    }
    catch (const GPhoto2::Error &error)
    {
        failure = std::current_exception();
        busy = error.busy();
        lost = error.deviceLost();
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
        else
        {
            LOG_WARNING(logger_gphoto2_camera(),
                        "A photo of {} bytes arrived after its capture was stopped and is dropped",
                        photo->jpeg.bytes().size());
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

    queue_.pop_front();
    busy_since_.reset();
    if (lost)
    {
        // The core hears about the loss before the failure, so it waits for
        // the camera instead of giving up.
        LOG_WARNING(logger_gphoto2_camera(), "Taking a photo failed, reconnecting: {}", describe(failure));
        dropDevice();
    }
    else
    {
        // The camera is still there, for example after a failed autofocus.
        // Only this photo fails, and the next one may work.
        LOG_WARNING(logger_gphoto2_camera(), "The camera could not take the photo: {}", describe(failure));
    }
    if (request->tryClaim())
    {
        request->fail(failure);
    }
}

stdexec::task<void> GPhoto2Camera::previewOnce()
{
    std::optional<EncodedImage> preview;
    try
    {
        preview = device_->capturePreview();
        preview_failures_ = 0;
    }
    catch (const GPhoto2::Error &error)
    {
        LOG_DEBUG(logger_gphoto2_camera(), "A live view frame failed: {}", error.what());
        // Other errors only cost a frame. Reconnecting for them would pause
        // every running countdown for nothing.
        if (error.deviceLost() and ++preview_failures_ >= options_.preview_failures_before_reconnect)
        {
            LOG_WARNING(logger_gphoto2_camera(), "Live view keeps failing, reconnecting");
            dropDevice();
        }
        co_return;
    }
    catch (...)
    {
        LOG_DEBUG(logger_gphoto2_camera(), "A live view frame failed: {}", describe(std::current_exception()));
        co_return;
    }
    auto frame = co_await offload(runtime_.workers, [this, &preview] { return decodePreview(*preview); });
    if (not frame.has_value())
    {
        LOG_DEBUG(logger_gphoto2_camera(), "Skipping a live view frame: {}", frame.error());
        co_return;
    }
    // Back on the camera thread, where the sink lives.
    if (frame->has_value() and sink_)
    {
        sink_(std::move(**frame));
    }
}

std::optional<PooledFrame> GPhoto2Camera::decodePreview(const EncodedImage &preview)
{
    auto decoded = decodeJpegInto(preview.bytes(), options_.live_view_target, pool_);
    if (not decoded.has_value())
    {
        LOG_DEBUG(logger_gphoto2_camera(), "Skipping a live view frame because every buffer is in use");
    }
    return decoded;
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

GPhoto2::Device &GPhoto2Camera::connectedDevice()
{
    if (device_ == nullptr)
    {
        throw GPhoto2::Error{"camera not connected", GPhoto2::Error::kNotConnected};
    }
    return *device_;
}

void GPhoto2Camera::applySettingTo(GPhoto2::Device &device, std::string_view id, std::string_view value)
{
    requireKnownSetting(id);
    const auto widget = resolve(device, id);
    if (not widget.has_value())
    {
        throw std::invalid_argument{std::format("The camera has no '{}' setting", id)};
    }
    if (widget->read_only)
    {
        throw std::invalid_argument{std::format("The camera does not let '{}' be changed", id)};
    }
    device.writeWidget(widget->name, value);
}

void GPhoto2Camera::applyDesiredSettings()
{
    // Applied in the curated order, so a setting that depends on another one
    // comes after it. Autofocus is an action, not a value an event keeps, so it
    // is never driven on connect. A setting the camera rejects must not keep
    // the camera from being used.
    for (const auto id : kCuratedSettings)
    {
        const auto it = desired_settings_.find(std::string{id});
        if (it == desired_settings_.end() or id == kAutofocusAction)
        {
            continue;
        }
        const auto &value = it->second;
        try
        {
            applySettingTo(*device_, id, value);
        }
        catch (const std::exception &error)
        {
            LOG_WARNING(logger_gphoto2_camera(), "Could not set {} to {}: {}", id, value, error.what());
        }
    }
    for (const auto &[id, value] : desired_settings_)
    {
        if (not std::ranges::contains(kCuratedSettings, id))
        {
            LOG_WARNING(logger_gphoto2_camera(), "Skipping the unknown camera setting {}", id);
        }
    }
}

void GPhoto2Camera::applyPhotoKeeping()
{
    if (not keep_photos_wish_)
    {
        device_->keepPhotos(false);
        photo_keeping_ = PhotoKeeping::Off;
        return;
    }
    // The capture target is not a curated setting, so it is written by its own name.
    std::string reason;
    try
    {
        const auto widget = device_->readWidget(kCaptureTargetWidget);
        if (not widget.has_value() or widget->read_only)
        {
            reason = "it has no capture target it may change";
        }
        else if (const auto card = std::ranges::find_if(widget->choices, containsCard); card == widget->choices.end())
        {
            reason = "its capture target has no card choice";
        }
        else
        {
            device_->writeWidget(kCaptureTargetWidget, *card);
            LOG_TRACE_L1(logger_gphoto2_camera(), "The capture target is now {}", *card);
        }
    }
    catch (const std::exception &error)
    {
        reason = std::format("the capture target could not be set: {}", error.what());
    }
    if (reason.empty())
    {
        device_->keepPhotos(true);
        photo_keeping_ = PhotoKeeping::OnCard;
        return;
    }
    LOG_WARNING(logger_gphoto2_camera(), "The photos cannot stay on the camera, because {}", reason);
    device_->keepPhotos(false);
    photo_keeping_ = PhotoKeeping::NotPossible;
}

SettingsSender GPhoto2Camera::readSettings()
{
    return onCameraThread(scope_, camera_thread_, [this] {
        auto &device = connectedDevice();
        std::vector<CameraSetting> settings;
        for (const auto id : kCuratedSettings)
        {
            if (auto widget = resolve(device, id))
            {
                settings.push_back(CameraSetting{.id = std::string{id},
                                                 .label = std::move(widget->label),
                                                 .kind = widget->kind,
                                                 .value = std::move(widget->value),
                                                 .choices = std::move(widget->choices),
                                                 .read_only = widget->read_only});
            }
        }
        return settings;
    });
}

DoneSender GPhoto2Camera::applySetting(std::string id, std::string value)
{
    return onCameraThread(scope_, camera_thread_, [this, id = std::move(id), value = std::move(value)] {
        // An unknown id is reported as such even without a camera.
        requireKnownSetting(id);
        applySettingTo(connectedDevice(), id, value);
    });
}

DoneSender GPhoto2Camera::focusNow()
{
    return applySetting(std::string{kAutofocusAction}, "1");
}

void GPhoto2Camera::setDesiredSettings(std::map<std::string, std::string> settings)
{
    scope_.spawn(stdexec::schedule(camera_thread_) |
                 stdexec::then([this, settings = std::move(settings)]() mutable noexcept {
                     desired_settings_ = std::move(settings);
                     // A connected camera gets them now. Every later connect applies them again.
                     if (device_ != nullptr)
                     {
                         applyDesiredSettings();
                     }
                 }));
}

void GPhoto2Camera::setKeepPhotosOnCamera(bool keep)
{
    scope_.spawn(stdexec::schedule(camera_thread_) | stdexec::then([this, keep]() noexcept {
                     keep_photos_wish_ = keep;
                     // A connected camera switches now. Every later connect applies the wish again.
                     if (device_ != nullptr)
                     {
                         applyPhotoKeeping();
                     }
                 }));
}

PhotoKeeping GPhoto2Camera::photoKeeping() const
{
    return photo_keeping_.load();
}
} // namespace Pbox
