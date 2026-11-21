// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/DeviceStatusBoard.hpp"
#include <algorithm>
#include <format>
#include <iterator>
#include <string>
#include <utility>
#include "Pbox/Box/Devices.hpp"

namespace Pbox
{
DeviceStatusBoard::DeviceStatusBoard()
{
    rows_.push_back({.name = "camera", .kind = DeviceKind::Camera});
}

std::vector<DeviceStatus> DeviceStatusBoard::rows() const
{
    const std::scoped_lock lock{rows_mutex_};
    auto rows = rows_;
    if (storage_ != nullptr)
    {
        const auto backlog = storage_->backlog();
        for (auto &row : rows)
        {
            const auto waiting = backlog.find(row.name);
            if (row.kind == DeviceKind::StorageTarget and waiting != backlog.end() and waiting->second > 0)
            {
                row.detail = std::format("{} Fotos warten", waiting->second);
                row.waiting = waiting->second;
            }
        }
        // The camera keeps no copy, so this is the one thing an operator must not miss.
        if (storage_->savesFailing())
        {
            rows.push_back({.name = "Event-Ordner",
                            .kind = DeviceKind::LocalFolder,
                            .health = DeviceHealth::Error,
                            .detail = "Das neueste Foto wurde nicht gespeichert. Ist der Speicher voll oder der "
                                      "USB-Stick weg?"});
        }
        else if (const auto free_bytes = storage_->freeBytes(); free_bytes.has_value() and *free_bytes < kLowSpaceBytes)
        {
            // Rounded down, so the page never claims more space than there is. The decimal comma is German.
            const auto tenths = *free_bytes / kFreeSpaceStep;
            rows.push_back({.name = "Event-Ordner",
                            .kind = DeviceKind::LocalFolder,
                            .health = DeviceHealth::Error,
                            .detail = std::format("Speicher fast voll: noch {},{} GB frei", tenths / 10, tenths % 10)});
        }
    }
    return rows;
}

void DeviceStatusBoard::resend(std::string target_id)
{
    // The rows' lock also guards the storage's lifetime, because it is let go of before the storage stops.
    const std::scoped_lock lock{rows_mutex_};
    if (storage_ != nullptr)
    {
        storage_->resend(std::move(target_id));
    }
}

void DeviceStatusBoard::setObserver(std::move_only_function<void()> changed)
{
    const std::scoped_lock lock{observer_mutex_};
    observer_ = std::move(changed);
}

void DeviceStatusBoard::setCameraHealth(DeviceHealth health)
{
    {
        const std::scoped_lock lock{rows_mutex_};
        // A camera in Error tells the staff what to do, because it comes back by itself once it is on again.
        const std::string detail = health == DeviceHealth::Error
                                       ? "Kamera aus- und wieder einschalten. Die Box findet sie danach von selbst."
                                       : "";
        if (rows_.front().health == health and rows_.front().detail == detail)
        {
            return;
        }
        rows_.front().health = health;
        rows_.front().detail = detail;
    }
    changed();
}

void DeviceStatusBoard::follow(BuiltDevices &devices, const BoxSettings &box)
{
    std::uint64_t generation{0};
    {
        const std::scoped_lock lock{rows_mutex_};
        generation = ++generation_;
        rows_.resize(1);
        if (devices.printer != nullptr)
        {
            rows_.push_back({.name = "printer", .kind = DeviceKind::Printer});
        }
        for (const auto &target : box.storage)
        {
            const bool left_out = std::ranges::any_of(devices.left_out, [&](const DeviceStatus &row) {
                return row.kind == DeviceKind::StorageTarget and row.name == target.id;
            });
            if (not left_out)
            {
                rows_.push_back({.name = target.id, .kind = DeviceKind::StorageTarget, .health = DeviceHealth::Ok});
            }
        }
        if (devices.share != nullptr and box.phone_download.has_value())
        {
            rows_.push_back({.name = "phone_download",
                             .kind = DeviceKind::PhoneDownload,
                             .health = DeviceHealth::Ok,
                             .detail = box.phone_download->address});
        }
        for (const auto &[id, buzzer] : devices.buzzers)
        {
            rows_.push_back({.name = id, .kind = DeviceKind::Buzzer});
        }
        if (devices.camera_light != nullptr)
        {
            rows_.push_back({.name = devices.camera_light_id, .kind = DeviceKind::CameraLight});
        }
        std::ranges::copy(devices.left_out, std::back_inserter(rows_));
        storage_ = devices.storage.get();
    }
    // Each device reports its current health at once and then every change, from its own thread.
    if (devices.printer != nullptr)
    {
        devices.printer->setHealthObserver(
            [this, generation](DeviceHealth health) { setHealth(generation, "printer", DeviceKind::Printer, health); });
    }
    for (auto &[id, buzzer] : devices.buzzers)
    {
        buzzer->setHealthObserver(
            [this, generation, id](DeviceHealth health) { setHealth(generation, id, DeviceKind::Buzzer, health); });
    }
    if (devices.camera_light != nullptr)
    {
        devices.camera_light->setHealthObserver([this, generation, id = devices.camera_light_id](DeviceHealth health) {
            setHealth(generation, id, DeviceKind::CameraLight, health);
        });
    }
    changed();
}

void DeviceStatusBoard::forget()
{
    {
        const std::scoped_lock lock{rows_mutex_};
        ++generation_;
        rows_.resize(1);
        storage_ = nullptr;
    }
    changed();
}

void DeviceStatusBoard::setHealth(std::uint64_t generation,
                                  const std::string &name,
                                  DeviceKind kind,
                                  DeviceHealth health)
{
    {
        const std::scoped_lock lock{rows_mutex_};
        if (generation != generation_)
        {
            return;
        }
        const auto row = std::ranges::find_if(
            rows_, [&](const DeviceStatus &entry) { return entry.kind == kind and entry.name == name; });
        if (row == rows_.end() or row->health == health)
        {
            return;
        }
        row->health = health;
    }
    changed();
}

void DeviceStatusBoard::changed()
{
    const std::scoped_lock lock{observer_mutex_};
    if (observer_)
    {
        observer_();
    }
}
} // namespace Pbox
