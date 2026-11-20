// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <cstdint>
#include <exception>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include <exec/any_sender_of.hpp>
#include <stdexec/execution.hpp>
#include "DeviceSenders.hpp"

namespace Pbox
{
enum class SettingKind : std::uint8_t
{
    Choice,
    Toggle,
    Range,
    Text,
    Action,
};

/// One curated camera setting as the admin menu shows it.
struct CameraSetting
{
    /// The curated id, for example "iso", independent of what the camera calls it.
    std::string id;
    /// The camera's own label.
    std::string label;
    SettingKind kind{SettingKind::Choice};
    std::string value;
    std::vector<std::string> choices;
    bool read_only{false};
    bool operator==(const CameraSetting &) const = default;
};

/// The settings the admin menu offers. Extending it later means adding an id here and to the device's name table.
inline constexpr std::array<std::string_view, 6> kCuratedSettings{
    "focusmode", "iso", "aperture", "shutterspeed", "exposurecompensation", "autofocus"};

/// Whether the camera's photos stay on its memory card after the box downloaded them.
enum class PhotoKeeping : std::uint8_t
{
    Off,
    OnCard,
    NotPossible,
};

using SettingsSender = ResultSender<std::vector<CameraSetting>>;

using DoneSender = ResultSender<>;

/// Camera settings the admin menu can read and change.
class CameraSettings
{
  public:
    CameraSettings() = default;
    CameraSettings(const CameraSettings &) = delete;
    CameraSettings &operator=(const CameraSettings &) = delete;
    CameraSettings(CameraSettings &&) = delete;
    CameraSettings &operator=(CameraSettings &&) = delete;
    virtual ~CameraSettings() = default;

    /// Only the curated settings the camera actually has, in kCuratedSettings order.
    virtual SettingsSender readSettings() = 0;

    /// Fails with std::invalid_argument for an unknown id, a value outside the choices or a read-only setting.
    virtual DoneSender applySetting(std::string id, std::string value) = 0;

    /// Lets the camera focus once now, so the admin can check the result in the live view.
    virtual DoneSender focusNow() = 0;

    /**
     * Remembers the settings an event wants.
     *
     * They are applied after every connect, so a camera that was swapped or
     * reconnected comes back configured. Entries the camera lacks are skipped.
     */
    virtual void setDesiredSettings(std::map<std::string, std::string> settings) = 0;

    /// The box keeps the photos on the camera's card from now on, or deletes them again. Applied on every connect.
    virtual void setKeepPhotosOnCamera(bool keep) = 0;

    /// Off when not asked for. NotPossible once a connected camera could not be switched to its card. Safe from any
    /// thread.
    virtual PhotoKeeping photoKeeping() const = 0;
};
} // namespace Pbox
