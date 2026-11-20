// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CaptureFiles.hpp"
#include <algorithm>
#include <chrono>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <Pbox/Devices/GPhoto2/Device.hpp>
#include <Pbox/Logging/Logger.hpp>
#include <boost/algorithm/string/predicate.hpp>
#include <boost/scope/scope_exit.hpp>
#include <gphoto2/gphoto2-result.h>

DEFINE_LOGGER(gphoto2);

namespace Pbox::GPhoto2::Detail
{
namespace
{
using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

bool isJpegExtension(const std::optional<std::string> &extension)
{
    return extension.has_value() and
           (boost::algorithm::iequals(*extension, "jpg") or boost::algorithm::iequals(*extension, "jpeg"));
}

bool isJpeg(const CameraFileRef &file)
{
    return isJpegExtension(extensionOf(file.name));
}

std::string_view kindName(CameraEvent::Kind kind)
{
    switch (kind)
    {
    case CameraEvent::Kind::Timeout:
        return "timeout";
    case CameraEvent::Kind::FileAdded:
        return "file added";
    case CameraEvent::Kind::CaptureComplete:
        return "capture complete";
    case CameraEvent::Kind::Other:
        return "other";
    }
    return "unknown";
}

std::string_view nameOf(const CameraEvent &event)
{
    return event.file.has_value() ? std::string_view{event.file->name} : std::string_view{};
}

long long millisecondsSince(CaptureIo &io, Clock::time_point start)
{
    return std::chrono::duration_cast<milliseconds>(io.now() - start).count();
}

// No photo depends on a clean-up, so a failed one only gets logged.
void removeFile(CaptureIo &io, const CameraFileRef &file)
{
    if (const int result = io.remove(file); result < GP_OK)
    {
        LOG_WARNING(logger_gphoto2(),
                    "Could not remove {}/{} from the camera: {}",
                    file.folder,
                    file.name,
                    gp_result_as_string(result));
    }
}

// Files reported now came too late for the last shot. They are never part of
// the next one. Time counts instead of events, because many other events can
// queue up in front of a leftover file.
void drainLeftovers(CaptureIo &io, bool keep_photos, milliseconds budget)
{
    const auto start = io.now();
    while (io.now() - start < budget)
    {
        CameraEvent event;
        try
        {
            event = io.waitForEvent(milliseconds{0});
        }
        catch (const std::exception &error)
        {
            // A camera that cannot report events can still take a photo.
            LOG_WARNING(logger_gphoto2(), "Could not look for files left from the last photo: {}", error.what());
            return;
        }
        LOG_TRACE_L1(logger_gphoto2(),
                     "Drain: {} {} after {} ms",
                     kindName(event.kind),
                     nameOf(event),
                     millisecondsSince(io, start));
        if (event.kind == CameraEvent::Kind::Timeout)
        {
            return;
        }
        if (event.kind == CameraEvent::Kind::FileAdded and event.file.has_value())
        {
            LOG_WARNING(logger_gphoto2(),
                        "{}/{} came too late for the last photo and is not part of the next one",
                        event.file->folder,
                        event.file->name);
            if (not keep_photos)
            {
                removeFile(io, *event.file);
            }
        }
    }
    LOG_WARNING(logger_gphoto2(), "The camera still reported events after {} ms of draining", budget.count());
}

// Waits for the rest of this shot's files. The JPEG may come after the RAW,
// and the RAW after capture-complete, so only a quiet camera after the JPEG
// or the budget ends the wait.
void collectFiles(CaptureIo &io, std::vector<CameraFileRef> &collected, const CaptureTiming &timing)
{
    const auto start = io.now();
    bool have_jpeg = isJpeg(collected.front());
    while (true)
    {
        const auto elapsed = io.now() - start;
        if (elapsed >= timing.budget)
        {
            LOG_TRACE_L1(logger_gphoto2(), "The wait for files used up its {} ms", timing.budget.count());
            return;
        }
        // Rounding up keeps a last sliver of budget from turning into a 0 ms poll loop.
        const auto left = std::chrono::ceil<milliseconds>(timing.budget - elapsed);
        const auto timeout = std::min(have_jpeg ? timing.quiet_after_jpeg : timing.wait_for_jpeg, left);
        CameraEvent event;
        try
        {
            event = io.waitForEvent(timeout);
        }
        catch (const std::exception &error)
        {
            LOG_WARNING(logger_gphoto2(),
                        "Stopped waiting for the photo's files after {} ms: {}",
                        millisecondsSince(io, start),
                        error.what());
            return;
        }
        LOG_TRACE_L1(logger_gphoto2(),
                     "Capture: {} {} after {} ms",
                     kindName(event.kind),
                     nameOf(event),
                     millisecondsSince(io, start));
        switch (event.kind)
        {
        case CameraEvent::Kind::Timeout:
            if (have_jpeg)
            {
                return;
            }
            break;
        case CameraEvent::Kind::FileAdded:
            // Some cameras report the path capture() returned once more.
            if (event.file.has_value() and not std::ranges::contains(collected, *event.file))
            {
                collected.push_back(*event.file);
                have_jpeg = have_jpeg or isJpeg(*event.file);
            }
            break;
        case CameraEvent::Kind::CaptureComplete:
        case CameraEvent::Kind::Other:
            break;
        }
    }
}
} // namespace

CameraPhoto captureFiles(CaptureIo &io, bool keep_photos, const CaptureTiming &timing)
{
    drainLeftovers(io, keep_photos, timing.drain_budget);

    std::vector<CameraFileRef> collected;
    // Room up front, so storing the returned file cannot fail once the camera holds it.
    collected.reserve(4);
    collected.push_back(io.capture());
    // Every file of this shot leaves the camera, whatever happens below. Files
    // left in the camera's RAM make later captures hang.
    const boost::scope::scope_exit clean_up{[&io, &collected] {
                                                for (const auto &file : collected)
                                                {
                                                    removeFile(io, file);
                                                }
                                            },
                                            not keep_photos};
    LOG_TRACE_L1(logger_gphoto2(), "The camera took {}/{}", collected.front().folder, collected.front().name);

    collectFiles(io, collected, timing);

    const CameraFileRef *jpeg{nullptr};
    const CameraFileRef *raw{nullptr};
    std::string raw_extension;
    for (const auto &file : collected)
    {
        auto extension = extensionOf(file.name);
        if (jpeg == nullptr and isJpegExtension(extension))
        {
            jpeg = &file;
        }
        else if (raw == nullptr and extension.has_value() and not isJpegExtension(extension))
        {
            raw = &file;
            raw_extension = std::move(*extension);
        }
        else
        {
            LOG_WARNING(logger_gphoto2(),
                        "{}/{} is neither the photo's JPEG nor its RAW and is not kept with it",
                        file.folder,
                        file.name);
        }
    }
    if (jpeg == nullptr)
    {
        throw Error{"The camera saved no JPEG. Set it to JPEG or RAW+JPEG", GP_ERROR_NOT_SUPPORTED};
    }
    LOG_TRACE_L1(logger_gphoto2(),
                 "The JPEG is {}, the RAW is {}",
                 jpeg->name,
                 raw != nullptr ? std::string_view{raw->name} : std::string_view{"missing"});

    CameraPhoto photo{.jpeg = io.download(*jpeg), .raw = std::nullopt};
    if (raw != nullptr)
    {
        // The JPEG is what guests see and print, so a lost RAW never costs the shot.
        try
        {
            photo.raw = RawPhoto{.bytes = io.download(*raw), .extension = std::move(raw_extension)};
        }
        catch (const std::exception &error)
        {
            LOG_WARNING(logger_gphoto2(),
                        "Could not download the RAW {}/{}, keeping only the JPEG: {}",
                        raw->folder,
                        raw->name,
                        error.what());
        }
    }
    return photo;
}

std::optional<std::string> extensionOf(std::string_view name)
{
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos)
    {
        return std::nullopt;
    }
    const auto extension = name.substr(dot + 1);
    const auto plain = [](char c) {
        return (c >= 'a' and c <= 'z') or (c >= 'A' and c <= 'Z') or (c >= '0' and c <= '9');
    };
    if (extension.empty() or extension.size() > 8 or not std::ranges::all_of(extension, plain))
    {
        return std::nullopt;
    }
    return std::string{extension};
}
} // namespace Pbox::GPhoto2::Detail
