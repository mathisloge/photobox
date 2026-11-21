// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <Pbox/Core/CameraPhoto.hpp>
#include <Pbox/Imaging/Image.hpp>
#include <exec/any_sender_of.hpp>
#include <stdexec/execution.hpp>
#include "DeviceSenders.hpp"
#include "WarningSource.hpp"

namespace Pbox
{
/// What a photo is named after, so the photos of one session stay together.
struct PhotoName
{
    std::string session_id;
    /// When the session started. All its photos carry this time.
    std::chrono::system_clock::time_point started;
    /// Which photo of the session it is, such as "photo", "shot-2" or "collage".
    std::string part;
    bool operator==(const PhotoName &) const = default;
};

/// A photo handed back after keeping it, and where it was written.
struct KeptPhoto
{
    EncodedImage image;
    /// Relative to the event folder, such as "photos/2026-11-14_20-15-03_single_photo.jpg". Empty when it could not be
    /// written.
    std::optional<std::string> file;
};

/// Below this many free bytes the guests are asked to tell the staff.
inline constexpr std::uint64_t kLowSpaceBytes{2'000'000'000};

/// Free space is told and shown in steps of 100 MB, so a few bytes more or less do not wake the box.
inline constexpr std::uint64_t kFreeSpaceStep{100'000'000};

/// Hears that freeBytes() or savesFailing() may have changed. Called on any thread.
using SpaceObserver = std::move_only_function<void()>;

using KeepSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(KeptPhoto)>, StopQuery>>;

/**
 * Where the box keeps every photo it takes.
 *
 * A photo must never be lost, so keeping one cannot fail or be stopped. A
 * photo that cannot be written is reported by the storage itself, and the
 * image still comes back, so it can be printed.
 */
class PhotoStorage : public WarningSource
{
  public:
    PhotoStorage() = default;
    PhotoStorage(const PhotoStorage &) = delete;
    PhotoStorage &operator=(const PhotoStorage &) = delete;
    PhotoStorage(PhotoStorage &&) = delete;
    PhotoStorage &operator=(PhotoStorage &&) = delete;
    virtual ~PhotoStorage() = default;

    /**
     * Hands the image back once it is written. It ignores stop requests and may complete on any thread.
     *
     * The RAW, when there is one, is written next to the JPEG under the same stem. The image does not wait for it,
     * because the RAW is written after the keep completes, and shutdown still waits for that. The shot is kept even
     * when only the RAW could not be written.
     */
    virtual KeepSender keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name) = 0;

    /// How many uploads wait for each target, by target id. Safe to call from any thread.
    virtual std::map<std::string, std::size_t> backlog() const
    {
        return {};
    }

    /// Whether the newest photo could not be saved, so the box may be keeping nothing. Safe to call from any thread.
    virtual bool savesFailing() const
    {
        return false;
    }

    /// The free bytes where the event folder lies, as last measured, or nothing before the first measurement. Safe from
    /// any thread.
    virtual std::optional<std::uint64_t> freeBytes() const
    {
        return std::nullopt;
    }

    /**
     * Safe from any thread. A new observer is called once right away, so a disk that is already low is noticed.
     *
     * An empty observer stops the calls. Once this returns, the old observer is not called again.
     */
    virtual void setSpaceObserver(SpaceObserver /*observer*/)
    {}

    /**
     * Queues every photo of the event for one target, skipping those already waiting for it.
     *
     * For a target that lost its copies. Safe to call from any thread, and the work happens later.
     */
    virtual void resend(std::string target_id) = 0;

    /**
     * Must complete before the storage is destroyed. No other call is allowed afterwards.
     *
     * The stop is asked for as soon as this is called, so several devices can stop together.
     */
    virtual ShutdownSender shutdown() = 0;
};
} // namespace Pbox
