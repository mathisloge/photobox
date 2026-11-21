// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>
#include <Pbox/Core/DeviceHealth.hpp>
#include "DeviceStatus.hpp"

namespace Pbox
{
struct BoxSettings;
struct BuiltDevices;
class PhotoStorage;

/**
 * What the admin's status page shows: one row per device.
 *
 * The camera comes first and stays for good, then the devices in use, then the
 * ones left out. The rows follow one set of devices at a time, and a late
 * report from an earlier set changes nothing. The set of devices must not be
 * destroyed before forget() or the next follow(), because their reports and
 * resend() come in here and the board reads the storage. The board must outlive
 * every device it follows.
 */
class DeviceStatusBoard
{
  public:
    /// Starts with the camera's row alone.
    DeviceStatusBoard();

    /// A change in the waiting photos says nothing, so a page reads this now and then as well. Safe from any thread.
    std::vector<DeviceStatus> rows() const;

    /// Queues every photo of the event for one storage target again. Safe from any thread.
    void resend(std::string target_id);

    /**
     * Called on any thread when a row changed, so the admin reads rows() again.
     *
     * Set it before the admin shows the page, and clear it before the admin
     * goes away. It may run while a device holds a lock of its own, so it must
     * not block.
     */
    void setObserver(std::move_only_function<void()> changed);

    /**
     * The camera's health is the box's to know, so the controller passes it on from the box's state.
     *
     * In Error the camera row's detail says how to bring it back, otherwise the detail is empty.
     */
    void setCameraHealth(DeviceHealth health);

    /// Lists the rows of these devices and follows their health. Runs where the devices are built.
    void follow(BuiltDevices &devices, const BoxSettings &box);

    /// Drops the rows of devices that are about to stop, so their last reports change nothing.
    void forget();

  private:
    void setHealth(std::uint64_t generation, const std::string &name, DeviceKind kind, DeviceHealth health);
    void changed();

    mutable std::mutex rows_mutex_;
    std::vector<DeviceStatus> rows_;
    // Each set of devices gets its own number, so a late report from an old set is ignored.
    std::uint64_t generation_{0};
    // Only read for the waiting photos. Empty while the devices change.
    PhotoStorage *storage_{nullptr};
    std::mutex observer_mutex_;
    std::move_only_function<void()> observer_;
};
} // namespace Pbox
