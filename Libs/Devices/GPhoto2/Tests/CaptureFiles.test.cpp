// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "CaptureFiles.hpp"
#include <chrono>
#include <cstddef>
#include <deque>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include <Pbox/Devices/GPhoto2/Device.hpp>
#include <catch2/catch_test_macros.hpp>
#include <gphoto2/gphoto2-result.h>

using namespace std::chrono_literals;
using Pbox::EncodedImage;
using Pbox::GPhoto2::Error;
using Pbox::GPhoto2::Detail::CameraEvent;
using Pbox::GPhoto2::Detail::CameraFileRef;
using Pbox::GPhoto2::Detail::captureFiles;
using Pbox::GPhoto2::Detail::CaptureIo;
using Pbox::GPhoto2::Detail::extensionOf;

namespace
{
CameraFileRef file(std::string name)
{
    return CameraFileRef{.folder = "/store_00020001/DCIM/100CANON", .name = std::move(name)};
}

CameraEvent added(std::string name)
{
    return CameraEvent{.kind = CameraEvent::Kind::FileAdded, .file = file(std::move(name))};
}

CameraEvent ofKind(CameraEvent::Kind kind)
{
    return CameraEvent{.kind = kind};
}

/// Each file's bytes are its name, so a test sees which file ended up where.
EncodedImage bytesOf(std::string_view name)
{
    std::vector<std::byte> bytes;
    for (const char c : name)
    {
        bytes.push_back(static_cast<std::byte>(c));
    }
    return EncodedImage{std::move(bytes)};
}

std::string textOf(const EncodedImage &image)
{
    std::string text;
    for (const std::byte b : image.bytes())
    {
        text.push_back(static_cast<char>(b));
    }
    return text;
}

/// A wait that throws instead of answering.
struct FailingWait
{};

/**
 * A camera that answers from scripts.
 *
 * Waits before capture() answer from drain, later ones from waits. An empty
 * script answers Timeout, or Other for a chattering camera. Every Timeout
 * moves the clock on by the wait's timeout, so a budget runs out the way it
 * would on a real camera. Every Other moves it on by other_step.
 */
class ScriptedIo final : public CaptureIo
{
  public:
    CameraFileRef capture() override
    {
        captured = true;
        captured_at = clock;
        removed_before_capture = removed;
        return returned;
    }

    CameraEvent waitForEvent(std::chrono::milliseconds timeout) override
    {
        // A flow that never stops waiting fails here instead of hanging the run.
        REQUIRE(++wait_calls < 1000);
        auto &script = captured ? waits : drain;
        if (script.empty() and (captured ? chatter_after_capture : chatter_before_capture))
        {
            clock += other_step;
            return ofKind(CameraEvent::Kind::Other);
        }
        if (script.empty())
        {
            clock += timeout;
            return ofKind(CameraEvent::Kind::Timeout);
        }
        auto next = std::move(script.front());
        script.pop_front();
        if (std::holds_alternative<FailingWait>(next))
        {
            throw Error{"Could not wait for a camera event", GP_ERROR_IO};
        }
        auto event = std::get<CameraEvent>(std::move(next));
        if (event.kind == CameraEvent::Kind::Timeout)
        {
            clock += timeout;
        }
        if (event.kind == CameraEvent::Kind::Other)
        {
            clock += other_step;
        }
        return event;
    }

    EncodedImage download(const CameraFileRef &which) override
    {
        downloaded.push_back(which);
        if (failing_downloads.contains(which.name))
        {
            throw Error{"Could not download the photo", GP_ERROR_IO};
        }
        return bytesOf(which.name);
    }

    int remove(const CameraFileRef &which) override
    {
        removed.push_back(which);
        return GP_OK;
    }

    std::chrono::steady_clock::time_point now() override
    {
        return clock;
    }

    std::deque<std::variant<CameraEvent, FailingWait>> drain;
    CameraFileRef returned{file("IMG_1.JPG")};
    std::deque<std::variant<CameraEvent, FailingWait>> waits;
    std::set<std::string> failing_downloads;
    // A chattering camera answers Other without end once its script is empty.
    bool chatter_before_capture{false};
    bool chatter_after_capture{false};
    std::chrono::milliseconds other_step{0};

    bool captured{false};
    std::vector<CameraFileRef> removed;
    std::vector<CameraFileRef> removed_before_capture;
    std::vector<CameraFileRef> downloaded;
    int wait_calls{0};
    std::chrono::steady_clock::time_point clock{};
    std::chrono::steady_clock::time_point captured_at{};
};
} // namespace

TEST_CASE("a JPEG alone is delivered and removed", "[gphoto2]")
{
    ScriptedIo io;
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE_FALSE(photo.raw.has_value());
    REQUIRE(io.removed == std::vector{file("IMG_1.JPG")});
}

TEST_CASE("the RAW returned first still finds the late JPEG", "[gphoto2]")
{
    ScriptedIo io;
    io.returned = file("IMG_1.CR3");
    io.waits.emplace_back(added("IMG_1.JPG"));
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE(photo.raw.has_value());
    REQUIRE(textOf(photo.raw->bytes) == "IMG_1.CR3");
    REQUIRE(photo.raw->extension == "CR3");
    REQUIRE(io.removed == std::vector{file("IMG_1.CR3"), file("IMG_1.JPG")});
}

TEST_CASE("a JPEG after capture-complete is still found", "[gphoto2]")
{
    ScriptedIo io;
    io.returned = file("IMG_1.CR3");
    io.waits.emplace_back(ofKind(CameraEvent::Kind::CaptureComplete));
    io.waits.emplace_back(added("IMG_1.JPG"));
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
}

TEST_CASE("a RAW after capture-complete is still found", "[gphoto2]")
{
    ScriptedIo io;
    io.waits.emplace_back(ofKind(CameraEvent::Kind::CaptureComplete));
    io.waits.emplace_back(added("IMG_1.CR3"));
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE(photo.raw.has_value());
    REQUIRE(textOf(photo.raw->bytes) == "IMG_1.CR3");
}

TEST_CASE("a leftover behind many other events is still drained", "[gphoto2]")
{
    ScriptedIo io;
    for (int i = 0; i < 30; ++i)
    {
        io.drain.emplace_back(ofKind(CameraEvent::Kind::Other));
    }
    io.drain.emplace_back(added("IMG_0.CR3"));
    const auto photo = captureFiles(io, false);
    REQUIRE_FALSE(photo.raw.has_value());
    REQUIRE(io.removed_before_capture == std::vector{file("IMG_0.CR3")});
}

TEST_CASE("a leftover from the last shot is not this shot's file", "[gphoto2]")
{
    ScriptedIo io;
    io.drain.emplace_back(added("IMG_0.CR3"));
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE_FALSE(photo.raw.has_value());
    REQUIRE(io.removed_before_capture == std::vector{file("IMG_0.CR3")});
    REQUIRE(io.downloaded == std::vector{file("IMG_1.JPG")});
}

TEST_CASE("a RAW alone fails and its file is removed", "[gphoto2]")
{
    ScriptedIo io;
    io.returned = file("IMG_1.NEF");
    try
    {
        captureFiles(io, false);
        FAIL("a capture without a JPEG must throw");
    }
    catch (const Error &error)
    {
        REQUIRE(error.code() == GP_ERROR_NOT_SUPPORTED);
        REQUIRE_FALSE(error.deviceLost());
    }
    REQUIRE(io.removed == std::vector{file("IMG_1.NEF")});
    // It waited the whole budget for a JPEG and no longer.
    REQUIRE(io.clock == std::chrono::steady_clock::time_point{} + 3000ms);
}

TEST_CASE("a failed RAW download still delivers the JPEG", "[gphoto2]")
{
    ScriptedIo io;
    io.waits.emplace_back(added("IMG_1.CR3"));
    io.failing_downloads.insert("IMG_1.CR3");
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE_FALSE(photo.raw.has_value());
    REQUIRE(io.removed == std::vector{file("IMG_1.JPG"), file("IMG_1.CR3")});
}

TEST_CASE("a failed JPEG download removes the files and throws", "[gphoto2]")
{
    ScriptedIo io;
    io.waits.emplace_back(added("IMG_1.CR3"));
    io.failing_downloads.insert("IMG_1.JPG");
    REQUIRE_THROWS_AS(captureFiles(io, false), Error);
    REQUIRE(io.removed == std::vector{file("IMG_1.JPG"), file("IMG_1.CR3")});
}

TEST_CASE("kept photos are never removed", "[gphoto2]")
{
    ScriptedIo io;
    io.drain.emplace_back(added("IMG_0.CR3"));
    io.waits.emplace_back(added("IMG_1.CR3"));
    const auto photo = captureFiles(io, true);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE(photo.raw.has_value());
    REQUIRE(textOf(photo.raw->bytes) == "IMG_1.CR3");
    REQUIRE(io.removed.empty());
}

TEST_CASE("a failing event wait keeps what was collected", "[gphoto2]")
{
    ScriptedIo io;
    io.waits.emplace_back(FailingWait{});
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE(io.removed == std::vector{file("IMG_1.JPG")});
}

TEST_CASE("a path reported twice is collected once", "[gphoto2]")
{
    ScriptedIo io;
    io.waits.emplace_back(added("IMG_1.JPG"));
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    REQUIRE(io.removed == std::vector{file("IMG_1.JPG")});
}

TEST_CASE("a camera that keeps reporting properties ends the wait once quiet", "[gphoto2]")
{
    ScriptedIo io;
    io.chatter_after_capture = true;
    io.other_step = 100ms;
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    // The JPEG came back with capture(), so the quiet window starts there.
    REQUIRE(io.clock - io.captured_at <= 500ms + 100ms);
}

TEST_CASE("a RAW among property events restarts the quiet window", "[gphoto2]")
{
    ScriptedIo io;
    io.other_step = 100ms;
    for (int i = 0; i < 4; ++i)
    {
        io.waits.emplace_back(ofKind(CameraEvent::Kind::Other));
    }
    io.waits.emplace_back(added("IMG_1.CR3"));
    io.chatter_after_capture = true;
    const auto photo = captureFiles(io, false);
    REQUIRE(photo.raw.has_value());
    REQUIRE(textOf(photo.raw->bytes) == "IMG_1.CR3");
    REQUIRE(io.clock - io.captured_at >= 400ms + 500ms);
    REQUIRE(io.clock - io.captured_at <= 400ms + 500ms + 100ms);
}

TEST_CASE("a chattering camera still drains quickly", "[gphoto2]")
{
    ScriptedIo io;
    io.chatter_before_capture = true;
    io.other_step = 100ms;
    const auto photo = captureFiles(io, false);
    REQUIRE(textOf(photo.jpeg) == "IMG_1.JPG");
    // The drain ends after about quiet_after_jpeg, well before its 1000 ms budget.
    REQUIRE(io.captured_at - std::chrono::steady_clock::time_point{} <= 500ms + 100ms);
}

TEST_CASE("extensions are plain words", "[gphoto2]")
{
    REQUIRE(extensionOf("IMG_1.CR3") == "CR3");
    REQUIRE(extensionOf("a.jpeg") == "jpeg");
    REQUIRE_FALSE(extensionOf("noext").has_value());
    REQUIRE_FALSE(extensionOf("a.c r3").has_value());
    REQUIRE_FALSE(extensionOf("a.toolongext").has_value());
}
