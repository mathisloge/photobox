// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <Pbox/Core/CameraPhoto.hpp>
#include <Pbox/Core/CameraSettings.hpp>
#include <Pbox/Imaging/Image.hpp>

namespace Pbox::GPhoto2
{
/// A libgphoto2 call failed. The code is gphoto2's own result code.
class Error : public std::runtime_error
{
  public:
    /// gphoto2's "I/O in progress". Canon bodies report it when they are not ready to take a photo yet.
    static constexpr int kBusy = -110;
    /// gphoto2's "Unknown model". Used when a call needs a camera and none is connected.
    static constexpr int kNotConnected = -105;

    Error(std::string_view what, int code);
    int code() const noexcept;
    /// A busy camera is still connected and may succeed when asked again.
    bool busy() const noexcept;
    /**
     * True when the camera or its connection is gone, so only reconnecting helps.
     *
     * Other errors leave the camera usable. A Canon reports a failed autofocus
     * as a plain error, for example, and asking again later may work.
     */
    bool deviceLost() const noexcept;

  private:
    int code_;
};

/// A gphoto2 config widget turned into plain data.
struct Widget
{
    std::string name;
    std::string label;
    SettingKind kind{SettingKind::Text};
    std::string value;
    std::vector<std::string> choices;
    bool read_only{false};
};

/**
 * One connected camera.
 *
 * Every call blocks until the camera answers, and libgphoto2 is not safe to
 * use from several threads for one camera. So a device lives on exactly one
 * executor thread.
 */
class Device
{
  public:
    Device() = default;
    Device(const Device &) = delete;
    Device &operator=(const Device &) = delete;
    Device(Device &&) = delete;
    Device &operator=(Device &&) = delete;
    virtual ~Device() = default;

    virtual std::string model() const = 0;
    /// Throws Error.
    virtual EncodedImage capturePreview() = 0;
    /// Takes a photo, downloads it and removes it from the camera. Throws Error.
    virtual CameraPhoto capturePhoto() = 0;
    /// From now on captures leave their files on the camera.
    virtual void keepPhotos(bool keep) = 0;
    /// Returns nothing if the camera has no setting with this name.
    virtual std::optional<Widget> readWidget(std::string_view name) = 0;
    /// Throws Error, or std::invalid_argument for a value the setting does not accept.
    virtual void writeWidget(std::string_view name, std::string_view value) = 0;
};

class DeviceFactory
{
  public:
    DeviceFactory() = default;
    DeviceFactory(const DeviceFactory &) = delete;
    DeviceFactory &operator=(const DeviceFactory &) = delete;
    DeviceFactory(DeviceFactory &&) = delete;
    DeviceFactory &operator=(DeviceFactory &&) = delete;
    virtual ~DeviceFactory() = default;

    /// Returns nothing when no camera is attached. Throws Error when one is found but cannot be opened.
    virtual std::unique_ptr<Device> connect() = 0;
};

/// Opens the first camera libgphoto2 detects.
std::unique_ptr<DeviceFactory> makeLibGPhoto2Factory();
} // namespace Pbox::GPhoto2
