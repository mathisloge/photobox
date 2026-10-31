// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/GPhoto2/SettingNames.hpp"
#include <algorithm>
#include <array>

namespace Pbox::GPhoto2
{
namespace
{
struct Entry
{
    std::string_view id;
    std::span<const std::string_view> names;
};

constexpr std::array<std::string_view, 2> kFocusMode{"focusmode", "focusmode2"};
constexpr std::array<std::string_view, 2> kIso{"iso", "isospeed"};
constexpr std::array<std::string_view, 2> kAperture{"aperture", "f-number"};
constexpr std::array<std::string_view, 2> kShutterSpeed{"shutterspeed", "shutterspeed2"};
constexpr std::array<std::string_view, 2> kExposureCompensation{"exposurecompensation", "exposurecompensation2"};
constexpr std::array<std::string_view, 2> kAutofocus{"autofocusdrive", "autofocus"};

constexpr std::array kEntries{
    Entry{"focusmode", kFocusMode},
    Entry{"iso", kIso},
    Entry{"aperture", kAperture},
    Entry{"shutterspeed", kShutterSpeed},
    Entry{"exposurecompensation", kExposureCompensation},
    Entry{"autofocus", kAutofocus},
};
} // namespace

std::span<const std::string_view> namesFor(std::string_view setting_id)
{
    const auto it = std::ranges::find(kEntries, setting_id, &Entry::id);
    return it == kEntries.end() ? std::span<const std::string_view>{} : it->names;
}
} // namespace Pbox::GPhoto2
