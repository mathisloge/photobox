// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <Pbox/Core/CameraPhoto.hpp>
#include <Pbox/Imaging/Image.hpp>

namespace Pbox::GPhoto2::Detail
{
/// Where a file lies on the camera.
struct CameraFileRef
{
    std::string folder;
    std::string name;
    bool operator==(const CameraFileRef &) const = default;
};

/// What one wait for a camera event brought.
struct CameraEvent
{
    enum class Kind : std::uint8_t
    {
        Timeout,
        FileAdded,
        CaptureComplete,
        Other
    };
    Kind kind{Kind::Timeout};
    /// Set for FileAdded.
    std::optional<CameraFileRef> file{};
};

/**
 * The libgphoto2 calls one capture needs.
 *
 * The capture flow only talks to the camera through this, so it can be tested
 * without one.
 */
class CaptureIo
{
  public:
    CaptureIo() = default;
    CaptureIo(const CaptureIo &) = delete;
    CaptureIo &operator=(const CaptureIo &) = delete;
    CaptureIo(CaptureIo &&) = delete;
    CaptureIo &operator=(CaptureIo &&) = delete;
    virtual ~CaptureIo() = default;

    /// Takes the photo and names the file the camera reports. Throws Error.
    virtual CameraFileRef capture() = 0;
    /// Waits at most this long for the next event. Throws Error.
    virtual CameraEvent waitForEvent(std::chrono::milliseconds timeout) = 0;
    /// Throws Error.
    virtual EncodedImage download(const CameraFileRef &file) = 0;
    /// gphoto2's result code. Below 0 the file could not be removed.
    virtual int remove(const CameraFileRef &file) = 0;
    /// The clock every wait of a capture is measured with.
    virtual std::chrono::steady_clock::time_point now() = 0;
};

/// How long a capture waits for its files.
struct CaptureTiming
{
    /// The longest wait for one event while this shot's JPEG is still missing.
    std::chrono::milliseconds wait_for_jpeg{1000};
    /// Once the JPEG is in, the capture ends after this long without an event. CaptureComplete does not end it.
    std::chrono::milliseconds quiet_after_jpeg{500};
    /// The longest time spent draining leftovers before the capture.
    std::chrono::milliseconds drain_budget{1000};
    /// The whole wait for files, from the end of capture().
    std::chrono::milliseconds budget{3000};
};

/**
 * Takes one photo with every file it adds, and deletes them unless keep_photos.
 *
 * Files the camera reports before the capture belong to an earlier shot. They
 * are drained first and never become part of this photo. The JPEG is
 * required. A RAW that cannot be downloaded only costs the RAW.
 *
 * Throws Error, also when the camera saved no JPEG.
 */
CameraPhoto captureFiles(CaptureIo &io, bool keep_photos, const CaptureTiming &timing = {});

/// The extension without the dot, as written, when it is 1 to 8 ASCII letters or digits. Nothing otherwise.
std::optional<std::string> extensionOf(std::string_view name);
} // namespace Pbox::GPhoto2::Detail
