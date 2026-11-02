// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/CameraSettings.hpp>
#include <stdexec/execution.hpp>

namespace Pbox::Testing
{
/// Camera settings a test sets up and looks at. Every answer comes at once, on the caller's thread.
class TestCameraSettings final : public CameraSettings
{
  public:
    SettingsSender readSettings() override
    {
        return stdexec::just() | stdexec::then([this] {
                   if (fail_reads)
                   {
                       throw std::runtime_error{"the camera does not answer"};
                   }
                   return settings;
               });
    }

    DoneSender applySetting(std::string id, std::string value) override
    {
        return stdexec::just() | stdexec::then([this, id = std::move(id), value = std::move(value)] {
                   const auto setting = std::ranges::find(settings, id, &CameraSetting::id);
                   if (setting == settings.end() or setting->read_only or
                       (not setting->choices.empty() and not std::ranges::contains(setting->choices, value)))
                   {
                       throw std::invalid_argument{"the camera cannot take this"};
                   }
                   setting->value = value;
                   applied.emplace_back(id, value);
               });
    }

    DoneSender focusNow() override
    {
        return stdexec::just() | stdexec::then([this] { ++focuses; });
    }

    void setDesiredSettings(std::map<std::string, std::string> wanted) override
    {
        desired = std::move(wanted);
    }

    std::vector<CameraSetting> settings;
    bool fail_reads{false};
    /// Every value it took, in order.
    std::vector<std::pair<std::string, std::string>> applied;
    int focuses{0};
    std::map<std::string, std::string> desired;
};
} // namespace Pbox::Testing
