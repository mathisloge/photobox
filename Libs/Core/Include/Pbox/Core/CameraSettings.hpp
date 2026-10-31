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

/// Lets type-erased senders forward a stop request to the operation they wrap.
using StopQuery = exec::queries<stdexec::inplace_stop_token(stdexec::get_stop_token_t) noexcept>;

using SettingsSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(std::vector<CameraSetting>),
                                                                       stdexec::set_error_t(std::exception_ptr),
                                                                       stdexec::set_stopped_t()>,
                                        StopQuery>>;

using DoneSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(),
                                                                       stdexec::set_error_t(std::exception_ptr),
                                                                       stdexec::set_stopped_t()>,
                                        StopQuery>>;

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
};
} // namespace Pbox
