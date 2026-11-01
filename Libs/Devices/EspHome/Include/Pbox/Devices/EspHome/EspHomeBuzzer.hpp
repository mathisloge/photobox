// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <Pbox/Core/Buzzer.hpp>
#include "EspHomeOptions.hpp"

namespace Pbox
{
/**
 * A buzzer flashed from EspHome/photobox-trigger-*.yaml.
 *
 * A press is the release of its button, PhotoTriggerButton. Its light is
 * StatusLight. The light it should show is sent again after every reconnect,
 * because the device may have restarted meanwhile.
 */
class EspHomeBuzzer final : public Buzzer
{
  public:
    /// Throws std::invalid_argument for an address it cannot use.
    explicit EspHomeBuzzer(EspHomeOptions options);
    /// Terminates unless shutdown() has completed.
    ~EspHomeBuzzer() override;

    void setPressObserver(PressObserver observer) override;
    void setHealthObserver(HealthObserver observer) override;
    void show(BuzzerLight light) override;
    ShutdownSender shutdown() override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace Pbox
