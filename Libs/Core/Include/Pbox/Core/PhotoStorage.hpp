// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <string>
#include <Pbox/Imaging/Image.hpp>
#include <exec/any_sender_of.hpp>
#include <stdexec/execution.hpp>
#include "DeviceSenders.hpp"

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

using KeepSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(EncodedImage)>, StopQuery>>;

/**
 * Where the box keeps every photo it takes.
 *
 * A photo must never be lost, so keeping one cannot fail or be stopped. A
 * photo that cannot be written is reported by the storage itself, and the
 * image still comes back, so it can be printed.
 */
class PhotoStorage
{
  public:
    PhotoStorage() = default;
    PhotoStorage(const PhotoStorage &) = delete;
    PhotoStorage &operator=(const PhotoStorage &) = delete;
    PhotoStorage(PhotoStorage &&) = delete;
    PhotoStorage &operator=(PhotoStorage &&) = delete;
    virtual ~PhotoStorage() = default;

    /// Hands the image back once it is written. It ignores stop requests and may complete on any thread.
    virtual KeepSender keep(EncodedImage image, PhotoName name) = 0;
};
} // namespace Pbox
