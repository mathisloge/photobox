// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <Pbox/Core/CameraLight.hpp>
#include "EspHomeOptions.hpp"

namespace Pbox
{
/// The light ring flashed from EspHome/photobox-camera.yaml. Its light is CameraLensLight.
class EspHomeCameraLight final : public CameraLight
{
  public:
    /// Throws std::invalid_argument for an address it cannot use.
    explicit EspHomeCameraLight(EspHomeOptions options);
    /// Terminates unless shutdown() has completed.
    ~EspHomeCameraLight() override;

    void setHealthObserver(HealthObserver observer) override;
    void show(CameraLightEffect effect) override;
    ShutdownSender shutdown() override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace Pbox
