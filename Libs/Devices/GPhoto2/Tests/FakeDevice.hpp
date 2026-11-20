// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <variant>
#include <Pbox/Devices/GPhoto2/Device.hpp>

namespace Pbox::Testing
{
/// What the scripted camera answers next. Without a scripted answer, a preview returns steady_preview or fails.
using Answer = std::variant<EncodedImage, CameraPhoto, std::exception_ptr>;

/// Everything a test wants to script or observe, shared with the devices the factory hands out.
struct FakeCameraScript
{
    std::mutex mutex;
    std::deque<Answer> previews;
    std::optional<EncodedImage> steady_preview;
    std::deque<Answer> captures;
    std::map<std::string, GPhoto2::Widget, std::less<>> widgets;
    std::vector<std::pair<std::string, std::string>> writes;
    std::atomic_int connects{0};
    int preview_calls{0};
    int capture_calls{0};
    int devices_destroyed{0};
    // Lets a test hold capturePhoto() inside the device until it says so.
    // Settings whose write fails like a camera that refuses it.
    std::set<std::string, std::less<>> failing_writes;
    // What the camera was last told about keeping photos.
    bool keeping{false};
    bool block_capture{false};
    bool capture_entered{false};
    std::condition_variable capture_released;
    std::condition_variable capture_started;
};

class FakeDevice final : public GPhoto2::Device
{
  public:
    explicit FakeDevice(std::shared_ptr<FakeCameraScript> script)
        : script_{std::move(script)}
    {}
    ~FakeDevice() override
    {
        const std::scoped_lock lock{script_->mutex};
        ++script_->devices_destroyed;
    }

    std::string model() const override
    {
        return "Fake EOS";
    }

    EncodedImage capturePreview() override
    {
        const std::scoped_lock lock{script_->mutex};
        ++script_->preview_calls;
        if (script_->previews.empty())
        {
            if (script_->steady_preview.has_value())
            {
                return copy(*script_->steady_preview);
            }
            throw GPhoto2::Error{"No preview scripted", -1};
        }
        auto answer = std::move(script_->previews.front());
        script_->previews.pop_front();
        return take(std::move(answer));
    }

    CameraPhoto capturePhoto() override
    {
        std::unique_lock lock{script_->mutex};
        ++script_->capture_calls;
        script_->capture_entered = true;
        script_->capture_started.notify_all();
        script_->capture_released.wait(lock, [this] { return not script_->block_capture; });
        if (script_->captures.empty())
        {
            throw GPhoto2::Error{"No photo scripted", -1};
        }
        auto answer = std::move(script_->captures.front());
        script_->captures.pop_front();
        return takePhoto(std::move(answer));
    }

    void keepPhotos(bool keep) override
    {
        const std::scoped_lock lock{script_->mutex};
        script_->keeping = keep;
    }

    std::optional<GPhoto2::Widget> readWidget(std::string_view name) override
    {
        const std::scoped_lock lock{script_->mutex};
        const auto it = script_->widgets.find(name);
        return it == script_->widgets.end() ? std::nullopt : std::optional{it->second};
    }

    void writeWidget(std::string_view name, std::string_view value) override
    {
        const std::scoped_lock lock{script_->mutex};
        const auto it = script_->widgets.find(name);
        if (it == script_->widgets.end())
        {
            throw GPhoto2::Error{"No such setting", -2};
        }
        if (script_->failing_writes.contains(name))
        {
            throw GPhoto2::Error{"The camera refused the write", -3};
        }
        // Rejects what libgphoto2 rejects, so tests see the same errors as with a real camera.
        if (it->second.read_only)
        {
            throw std::invalid_argument{"The setting is read-only"};
        }
        if (it->second.kind == SettingKind::Choice and not std::ranges::contains(it->second.choices, value))
        {
            throw std::invalid_argument{"Not one of the setting's choices"};
        }
        it->second.value = std::string{value};
        script_->writes.emplace_back(std::string{name}, std::string{value});
    }

  private:
    static EncodedImage copy(const EncodedImage &image)
    {
        return EncodedImage{std::vector<std::byte>(image.bytes().begin(), image.bytes().end())};
    }

    static EncodedImage take(Answer answer)
    {
        if (auto *error = std::get_if<std::exception_ptr>(&answer))
        {
            std::rethrow_exception(*error);
        }
        return std::move(std::get<EncodedImage>(answer));
    }

    // A scripted JPEG stands for a camera that saves no RAW.
    static CameraPhoto takePhoto(Answer answer)
    {
        if (auto *error = std::get_if<std::exception_ptr>(&answer))
        {
            std::rethrow_exception(*error);
        }
        if (auto *photo = std::get_if<CameraPhoto>(&answer))
        {
            return std::move(*photo);
        }
        return CameraPhoto{.jpeg = std::move(std::get<EncodedImage>(answer))};
    }

    std::shared_ptr<FakeCameraScript> script_;
};

/// Hands out devices in a scripted order: nothing (no camera), a device, or an error.
class FakeFactory final : public GPhoto2::DeviceFactory
{
  public:
    enum class Next
    {
        NoCamera,
        Device,
        Fail,
    };

    FakeFactory(std::shared_ptr<FakeCameraScript> script, std::deque<Next> plan)
        : script_{std::move(script)}
        , plan_{std::move(plan)}
    {}

    std::unique_ptr<GPhoto2::Device> connect() override
    {
        ++script_->connects;
        const auto next = plan_.empty() ? Next::Device : plan_.front();
        if (not plan_.empty())
        {
            plan_.pop_front();
        }
        switch (next)
        {
        case Next::NoCamera:
            return nullptr;
        case Next::Fail:
            throw GPhoto2::Error{"Camera refused to open", -3};
        case Next::Device:
            break;
        }
        return std::make_unique<FakeDevice>(script_);
    }

  private:
    std::shared_ptr<FakeCameraScript> script_;
    std::deque<Next> plan_;
};
} // namespace Pbox::Testing
