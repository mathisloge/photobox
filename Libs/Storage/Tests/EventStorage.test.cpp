// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/WarningBoard.hpp>
#include <Pbox/Storage/EventStorage.hpp>
#include <Pbox/Testing/Drive.hpp>
#include <Pbox/Testing/ManualExecutor.hpp>
#include <Pbox/Testing/TempDir.hpp>
#include <Pbox/Testing/TestTarget.hpp>
#include <catch2/catch_test_macros.hpp>
#include <exec/async_scope.hpp>

using namespace std::chrono_literals;

namespace
{
constexpr auto kStart = std::chrono::sys_days{std::chrono::year{2026} / 11 / 14} + std::chrono::hours{20} +
                        std::chrono::minutes{15} + std::chrono::seconds{3};
constexpr std::string_view kFirstName = "2026-11-14_20-15-03_single_photo.jpg";

std::vector<std::byte> bytesOf(std::string_view text)
{
    std::vector<std::byte> bytes;
    for (const char c : text)
    {
        bytes.push_back(static_cast<std::byte>(c));
    }
    return bytes;
}

std::vector<std::byte> contentOf(const std::filesystem::path &file)
{
    std::ifstream in{file, std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{in}, {}};
    return bytesOf(text);
}

std::string textOf(const std::filesystem::path &file)
{
    std::ifstream in{file};
    return {std::istreambuf_iterator<char>{in}, {}};
}

std::exception_ptr offline()
{
    return std::make_exception_ptr(std::runtime_error{"the server is offline"});
}

Pbox::EventStorageOptions inFolder(const std::filesystem::path &event_folder, Pbox::EventStorageOptions options)
{
    options.event_folder = event_folder;
    options.event_id = "mein-event";
    return options;
}

// An event storage with the targets "a" and "b", run on a manual storage thread.
struct Rig
{
    /// Whether the storage opens and measures before the test goes on, or only once the test runs its thread.
    enum class Opening : std::uint8_t
    {
        Now,
        Later,
    };

    /// The folder and the event id are set here, so the options only carry what a test changes.
    explicit Rig(const std::filesystem::path &event_folder,
                 Pbox::EventStorageOptions options = {},
                 Opening opening = Opening::Now)
        : storage{Pbox::ExecutorScheduler{thread}, inFolder(event_folder, std::move(options)), targets()}
    {
        if (opening == Opening::Now)
        {
            thread.runReady();
        }
    }
    Rig(const Rig &) = delete;
    Rig &operator=(const Rig &) = delete;
    Rig(Rig &&) = delete;
    Rig &operator=(Rig &&) = delete;
    ~Rig()
    {
        shutDown();
    }

    std::vector<Pbox::NamedTarget> targets()
    {
        auto first = std::make_unique<Pbox::Testing::TestTarget>();
        auto second = std::make_unique<Pbox::Testing::TestTarget>();
        a = first.get();
        b = second.get();
        std::vector<Pbox::NamedTarget> named;
        named.emplace_back("a", std::move(first));
        named.emplace_back("b", std::move(second));
        return named;
    }

    /// The optional RAW is its content and its extension.
    std::vector<std::byte> keep(std::string_view content,
                                std::string part = "photo",
                                std::optional<std::pair<std::string, std::string>> raw = {})
    {
        exec::async_scope scope;
        std::optional<Pbox::KeptPhoto> back;
        std::optional<Pbox::RawPhoto> raw_photo;
        if (raw.has_value())
        {
            raw_photo = Pbox::RawPhoto{.bytes = Pbox::EncodedImage{bytesOf(raw->first)}, .extension = raw->second};
        }
        scope.spawn(storage.keep(Pbox::EncodedImage{bytesOf(content)},
                                 std::move(raw_photo),
                                 {.session_id = "single", .started = kStart, .part = std::move(part)}) |
                    stdexec::then([&](Pbox::KeptPhoto kept) { back = std::move(kept); }));
        thread.runReady();
        stdexec::sync_wait(scope.on_empty());
        REQUIRE(back.has_value());
        file = back->file;
        const auto data = back->image.bytes();
        return {data.begin(), data.end()};
    }

    void shutDown()
    {
        if (not std::exchange(shut_down, true))
        {
            Pbox::Testing::drive(thread, storage.shutdown());
        }
    }

    Pbox::Testing::ManualExecutor thread;
    Pbox::Testing::TestTarget *a{nullptr};
    Pbox::Testing::TestTarget *b{nullptr};
    Pbox::EventStorage storage;
    /// The file the last keep reported.
    std::optional<std::string> file;
    bool shut_down{false};
};

struct Folder
{
    Pbox::Testing::TempDir dir;
    std::filesystem::path event = dir.path() / "events" / "mein-event";
};
} // namespace

TEST_CASE("a kept photo is written and handed back", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    REQUIRE(rig.keep("jpeg bytes") == bytesOf("jpeg bytes"));
    REQUIRE(contentOf(folder.event / "photos" / kFirstName) == bytesOf("jpeg bytes"));
    REQUIRE(rig.file == "photos/" + std::string{kFirstName});
    for (const auto &entry : std::filesystem::directory_iterator{folder.event / "photos"})
    {
        REQUIRE(entry.path().extension() == ".jpg");
    }
    rig.a->completeUpload();
    rig.b->completeUpload();
    rig.thread.runReady();
}

TEST_CASE("names never overwrite", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.keep("first");
    rig.keep("second");
    REQUIRE(contentOf(folder.event / "photos" / kFirstName) == bytesOf("first"));
    REQUIRE(contentOf(folder.event / "photos" / "2026-11-14_20-15-03_single_photo_2.jpg") == bytesOf("second"));
}

TEST_CASE("every target gets every photo in order", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.keep("1", "shot-1");
    rig.keep("2", "shot-2");
    rig.keep("3", "collage");
    REQUIRE(rig.storage.backlog() == std::map<std::string, std::size_t>{{"a", 3}, {"b", 3}});
    REQUIRE(rig.a->oldestUpload().file == folder.event / "photos" / "2026-11-14_20-15-03_single_shot-1.jpg");
    for (auto *target : {rig.a, rig.b})
    {
        while (target->pendingUploads() > 0)
        {
            target->completeUpload();
            rig.thread.runReady();
        }
    }
    const std::vector<std::string> expected{"mein-event/2026-11-14_20-15-03_single_shot-1.jpg",
                                            "mein-event/2026-11-14_20-15-03_single_shot-2.jpg",
                                            "mein-event/2026-11-14_20-15-03_single_collage.jpg"};
    REQUIRE(rig.a->completed() == expected);
    REQUIRE(rig.b->completed() == expected);
    REQUIRE(textOf(folder.event / "uploads.txt").empty());
}

TEST_CASE("a failing target waits longer each time", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.keep("photo");
    rig.b->completeUpload();
    for (const auto wait : {10s, 20s, 40s, 80s, 160s, 320s, 600s, 600s})
    {
        REQUIRE(rig.a->pendingUploads() == 1);
        rig.a->failUpload(offline());
        rig.thread.runReady();
        rig.thread.advanceBy(wait - 1s);
        REQUIRE(rig.a->pendingUploads() == 0);
        rig.thread.advanceBy(1s);
    }
    rig.a->completeUpload();
    rig.thread.runReady();
    // A success starts the waits over.
    rig.keep("next");
    rig.b->completeUpload();
    rig.a->failUpload(offline());
    rig.thread.runReady();
    rig.thread.advanceBy(10s);
    REQUIRE(rig.a->pendingUploads() == 1);
}

TEST_CASE("an hour offline loses nothing", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    for (int photo = 1; photo <= 5; ++photo)
    {
        rig.keep(std::to_string(photo), std::format("shot-{}", photo));
        // The other target is not held up.
        REQUIRE(rig.b->pendingUploads() == 1);
        rig.b->completeUpload();
        rig.thread.runReady();
        for (int minute = 0; minute < 12; ++minute)
        {
            if (rig.a->pendingUploads() > 0)
            {
                rig.a->failUpload(offline());
                rig.thread.runReady();
            }
            rig.thread.advanceBy(60s);
        }
    }
    REQUIRE(rig.b->completed().size() == 5);
    REQUIRE(rig.storage.backlog().at("a") == 5);
    // At most ten minutes until the next attempt, even after an hour.
    rig.thread.advanceBy(600s);
    while (rig.a->pendingUploads() > 0)
    {
        rig.a->completeUpload();
        rig.thread.runReady();
    }
    REQUIRE(rig.a->completed() == rig.b->completed());
}

TEST_CASE("the queue survives a restart", "[storage]")
{
    const Folder folder;
    {
        Rig rig{folder.event};
        rig.keep("1", "shot-1");
        rig.keep("2", "shot-2");
        while (rig.b->pendingUploads() > 0)
        {
            rig.b->completeUpload();
            rig.thread.runReady();
        }
    }
    Rig again{folder.event};
    REQUIRE(again.storage.backlog().at("a") == 2);
    REQUIRE(again.b->pendingUploads() == 0);
    while (again.a->pendingUploads() > 0)
    {
        again.a->completeUpload();
        again.thread.runReady();
    }
    REQUIRE(again.a->completed() == std::vector<std::string>{"mein-event/2026-11-14_20-15-03_single_shot-1.jpg",
                                                             "mein-event/2026-11-14_20-15-03_single_shot-2.jpg"});
}

TEST_CASE("leftover temp files are ignored", "[storage]")
{
    const Folder folder;
    std::filesystem::create_directories(folder.event / "photos");
    std::ofstream{folder.event / "photos" / "x.jpg.tmp"} << "half";
    Rig rig{folder.event};
    REQUIRE(rig.a->pendingUploads() == 0);
    REQUIRE(rig.storage.backlog().at("a") == 0);
}

TEST_CASE("an unwritable folder still hands the photo back", "[storage]")
{
    const Folder folder;
    std::filesystem::create_directories(folder.event);
    // A file where the photos folder belongs makes every write fail.
    std::ofstream{folder.event / "photos"} << "not a folder";
    Rig rig{folder.event};
    REQUIRE(rig.keep("photo") == bytesOf("photo"));
    REQUIRE_FALSE(rig.file.has_value());
    REQUIRE(rig.a->pendingUploads() == 0);
    REQUIRE(rig.storage.backlog().at("a") == 0);
}

TEST_CASE("a failed save is told until a save works again", "[storage]")
{
    const Folder folder;
    std::filesystem::create_directories(folder.event);
    std::ofstream{folder.event / "photos"} << "not a folder";
    Rig rig{folder.event};
    REQUIRE_FALSE(rig.storage.savesFailing());
    rig.keep("photo");
    REQUIRE(rig.storage.savesFailing());

    std::filesystem::remove(folder.event / "photos");
    rig.keep("photo");
    REQUIRE(rig.file.has_value());
    REQUIRE_FALSE(rig.storage.savesFailing());
}

TEST_CASE("shutdown finishes a photo being written", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    exec::async_scope scope;
    bool handed_back{false};
    scope.spawn(rig.storage.keep(Pbox::EncodedImage{bytesOf("late")},
                                 std::nullopt,
                                 {.session_id = "single", .started = kStart, .part = "photo"}) |
                stdexec::then([&](Pbox::KeptPhoto) { handed_back = true; }));
    rig.shutDown();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(handed_back);
    REQUIRE(contentOf(folder.event / "photos" / kFirstName) == bytesOf("late"));
    REQUIRE(textOf(folder.event / "uploads.txt") ==
            std::format("a\tphotos/{}\nb\tphotos/{}\n", kFirstName, kFirstName));
}

TEST_CASE("a photo deleted while it waits is dropped", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.keep("1", "shot-1");
    rig.keep("2", "shot-2");
    rig.a->failUpload(offline());
    rig.thread.runReady();
    std::filesystem::remove(folder.event / "photos" / "2026-11-14_20-15-03_single_shot-1.jpg");
    rig.thread.advanceBy(10s);
    // The next try skips the deleted photo and goes on with the one behind it.
    REQUIRE(rig.a->oldestUpload().remote_path == "mein-event/2026-11-14_20-15-03_single_shot-2.jpg");
}

TEST_CASE("a removed target's uploads are forgotten", "[storage]")
{
    const Folder folder;
    {
        Rig rig{folder.event};
        rig.keep("1", "shot-1");
        rig.keep("2", "shot-2");
        REQUIRE(rig.storage.backlog().at("b") == 2);
    }
    Pbox::forgetUploads(folder.event, {"b"});
    Rig rig{folder.event};
    REQUIRE(rig.storage.backlog().at("b") == 0);
    REQUIRE(rig.storage.backlog().at("a") == 2);
    REQUIRE(rig.b->pendingUploads() == 0);
    const auto queue = textOf(folder.event / "uploads.txt");
    REQUIRE_FALSE(queue.contains("b\t"));
    REQUIRE(queue.contains("a\t"));
}

TEST_CASE("forgetting leaves an event without a queue and without such lines alone", "[storage]")
{
    const Folder folder;
    {
        Rig rig{folder.event};
        rig.keep("1", "shot-1");
    }
    const auto file = folder.event / "uploads.txt";
    const auto before = std::filesystem::last_write_time(file);
    const auto queue = textOf(file);
    Pbox::forgetUploads(folder.event, {"nobody"});
    REQUIRE(textOf(file) == queue);
    REQUIRE(std::filesystem::last_write_time(file) == before);
    const auto other = folder.dir.path() / "events" / "ohne-fotos";
    std::filesystem::create_directories(other);
    Pbox::forgetUploads(other, {"b"});
    REQUIRE_FALSE(std::filesystem::exists(other / "uploads.txt"));
}

// The queue may hold copies that wait for targets, so a save must never replace what could not be read.
TEST_CASE("a queue that cannot be read is never overwritten", "[storage]")
{
    const Folder folder;
    const auto file = folder.event / "uploads.txt";
    std::filesystem::create_directories(folder.event);
    std::ofstream{file} << "cloud\tphotos/lost.jpg\n";
    std::filesystem::permissions(file, std::filesystem::perms::none);
    // Root may read anything, so the file would simply open there.
    if (std::ifstream{file}.good())
    {
        std::filesystem::permissions(file, std::filesystem::perms::owner_all);
        SKIP("The tests run as root, so nothing is unreadable");
    }
    {
        Rig rig{folder.event};
        rig.keep("1", "shot-1");
        rig.storage.resend("a");
        rig.thread.runReady();
    }
    std::filesystem::permissions(file, std::filesystem::perms::owner_all);
    REQUIRE(textOf(file) == "cloud\tphotos/lost.jpg\n");
}

TEST_CASE("forgetting leaves a queue that cannot be read as it is", "[storage]")
{
    const Folder folder;
    const auto file = folder.event / "uploads.txt";
    std::filesystem::create_directories(folder.event);
    std::ofstream{file} << "b\tphotos/lost.jpg\n";
    std::filesystem::permissions(file, std::filesystem::perms::none);
    if (std::ifstream{file}.good())
    {
        std::filesystem::permissions(file, std::filesystem::perms::owner_all);
        SKIP("The tests run as root, so nothing is unreadable");
    }
    Pbox::forgetUploads(folder.event, {"b"});
    std::filesystem::permissions(file, std::filesystem::perms::owner_all);
    REQUIRE(textOf(file) == "b\tphotos/lost.jpg\n");
}

TEST_CASE("a target left in box.json keeps its uploads", "[storage]")
{
    const Folder folder;
    {
        Rig rig{folder.event};
        rig.keep("1", "shot-1");
        rig.keep("2", "shot-2");
    }
    Rig rig{folder.event};
    REQUIRE(rig.storage.backlog().at("a") == 2);
    REQUIRE(rig.storage.backlog().at("b") == 2);
    REQUIRE(textOf(folder.event / "uploads.txt").contains("b\t"));
}

TEST_CASE("resend queues every photo once more", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.keep("1", "shot-1");
    rig.keep("2", "shot-2");
    rig.keep("3", "shot-3");
    // Two have reached the target, and one still waits for it.
    for (int done = 0; done < 2; ++done)
    {
        rig.b->completeUpload();
        rig.thread.runReady();
    }
    REQUIRE(rig.storage.backlog().at("b") == 1);
    const auto a_before = rig.storage.backlog().at("a");
    // A file still being written is no photo yet.
    std::ofstream{folder.event / "photos" / "half.jpg.tmp"} << "x";
    rig.storage.resend("b");
    rig.thread.runReady();
    REQUIRE(rig.storage.backlog().at("b") == 3);
    REQUIRE(rig.storage.backlog().at("a") == a_before);
    // It survives a restart like any other upload.
    REQUIRE(textOf(folder.event / "uploads.txt").contains("b\tphotos/2026-11-14_20-15-03_single_shot-1.jpg"));
}

TEST_CASE("resend to an unknown target or without photos changes nothing", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.storage.resend("a");
    rig.storage.resend("nope");
    rig.thread.runReady();
    REQUIRE(rig.storage.backlog().at("a") == 0);
    REQUIRE_FALSE(rig.storage.backlog().contains("nope"));
}

TEST_CASE("uploads wait while their target is not set up", "[storage]")
{
    const Folder folder;
    {
        Rig rig{folder.event};
        rig.keep("1", "shot-1");
        while (rig.a->pendingUploads() > 0)
        {
            rig.a->completeUpload();
            rig.thread.runReady();
        }
    }
    // A start with only target "a", as after a typo in box.json, keeps the line for "b".
    {
        Pbox::Testing::ManualExecutor thread;
        std::vector<Pbox::NamedTarget> only_a;
        auto a = std::make_unique<Pbox::Testing::TestTarget>();
        only_a.emplace_back("a", std::move(a));
        Pbox::EventStorage storage{Pbox::ExecutorScheduler{thread},
                                   {.event_folder = folder.event, .event_id = "mein-event"},
                                   std::move(only_a)};
        thread.runReady();
        Pbox::Testing::drive(thread, storage.shutdown());
    }
    REQUIRE(textOf(folder.event / "uploads.txt").contains("b\tphotos/2026-11-14_20-15-03_single_shot-1.jpg"));
    // Once "b" is back, the photo reaches it.
    Rig again{folder.event};
    REQUIRE(again.b->pendingUploads() == 1);
    again.b->completeUpload();
    again.thread.runReady();
    REQUIRE(again.b->completed() == std::vector<std::string>{"mein-event/2026-11-14_20-15-03_single_shot-1.jpg"});
}

TEST_CASE("a RAW is written next to its JPEG", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.keep("jpeg", "photo", std::pair<std::string, std::string>{"raw", "CR3"});
    REQUIRE(contentOf(folder.event / "photos" / kFirstName) == bytesOf("jpeg"));
    REQUIRE(contentOf(folder.event / "photos" / "2026-11-14_20-15-03_single_photo.CR3") == bytesOf("raw"));
}

TEST_CASE("a name clash moves the JPEG and its RAW together", "[storage]")
{
    const Folder folder;
    std::filesystem::create_directories(folder.event / "photos");
    std::ofstream{folder.event / "photos" / "2026-11-14_20-15-03_single_photo.CR3"} << "old";
    Rig rig{folder.event};
    rig.keep("jpeg", "photo", std::pair<std::string, std::string>{"raw", "CR3"});
    REQUIRE(std::filesystem::exists(folder.event / "photos" / "2026-11-14_20-15-03_single_photo_2.jpg"));
    REQUIRE(std::filesystem::exists(folder.event / "photos" / "2026-11-14_20-15-03_single_photo_2.CR3"));
    REQUIRE_FALSE(std::filesystem::exists(folder.event / "photos" / kFirstName));
}

TEST_CASE("every target gets the JPEG before its RAW", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    rig.keep("jpeg", "photo", std::pair<std::string, std::string>{"raw", "CR3"});
    rig.thread.runReady();
    rig.a->completeUpload();
    rig.thread.runReady();
    rig.a->completeUpload();
    rig.thread.runReady();
    REQUIRE(rig.a->completed() == std::vector<std::string>{"mein-event/2026-11-14_20-15-03_single_photo.jpg",
                                                           "mein-event/2026-11-14_20-15-03_single_photo.CR3"});
}

TEST_CASE("a RAW that cannot be written keeps the JPEG", "[storage]")
{
    const Folder folder;
    const auto blocker = folder.event / "photos" / "2026-11-14_20-15-03_single_photo.CR3.tmp";
    std::filesystem::create_directories(blocker);
    std::ofstream{blocker / "inside"} << "x";
    Rig rig{folder.event};
    rig.keep("jpeg", "photo", std::pair<std::string, std::string>{"raw", "CR3"});
    REQUIRE(rig.file == "photos/" + std::string{kFirstName});
    REQUIRE_FALSE(std::filesystem::exists(folder.event / "photos" / "2026-11-14_20-15-03_single_photo.CR3"));
    REQUIRE_FALSE(rig.storage.savesFailing());
    REQUIRE(textOf(folder.event / "uploads.txt") ==
            std::format("a\tphotos/{}\nb\tphotos/{}\n", kFirstName, kFirstName));
}

namespace
{
constexpr std::string_view kFirstRaw = "2026-11-14_20-15-03_single_photo.CR3";

Pbox::RawPhoto rawOf(std::string_view content)
{
    return {.bytes = Pbox::EncodedImage{bytesOf(content)}, .extension = "CR3"};
}

// The upload queue after the first JPEG and then its RAW were queued for "a" and "b".
std::string jpegThenRaw()
{
    return std::format("a\tphotos/{0}\nb\tphotos/{0}\na\tphotos/{1}\nb\tphotos/{1}\n", kFirstName, kFirstRaw);
}
} // namespace

TEST_CASE("a keep completes before its RAW is written", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    const auto raw_file = folder.event / "photos" / kFirstRaw;
    exec::async_scope scope;
    std::optional<Pbox::KeptPhoto> back;
    bool raw_there_when_back{true};
    std::string queued_when_back;
    scope.spawn(rig.storage.keep(Pbox::EncodedImage{bytesOf("jpeg")},
                                 rawOf("raw"),
                                 {.session_id = "single", .started = kStart, .part = "photo"}) |
                stdexec::then([&](Pbox::KeptPhoto kept) {
                    // The receiver runs on the storage thread, so nothing else has run there yet.
                    raw_there_when_back = std::filesystem::exists(raw_file);
                    queued_when_back = textOf(folder.event / "uploads.txt");
                    back = std::move(kept);
                }));
    rig.thread.runReady();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(back.has_value());
    REQUIRE(back->file == "photos/" + std::string{kFirstName});
    REQUIRE_FALSE(raw_there_when_back);
    REQUIRE(queued_when_back == std::format("a\tphotos/{0}\nb\tphotos/{0}\n", kFirstName));
    // The storage thread wrote and queued the RAW right after.
    REQUIRE(contentOf(raw_file) == bytesOf("raw"));
    REQUIRE(textOf(folder.event / "uploads.txt") == jpegThenRaw());
}

TEST_CASE("shutdown finishes a RAW still being written", "[storage]")
{
    const Folder folder;
    Rig rig{folder.event};
    const auto raw_file = folder.event / "photos" / kFirstRaw;
    exec::async_scope scope;
    bool raw_there_at_shutdown{true};
    bool shut_down{false};
    rig.shut_down = true;
    scope.spawn(rig.storage.keep(Pbox::EncodedImage{bytesOf("jpeg")},
                                 rawOf("raw"),
                                 {.session_id = "single", .started = kStart, .part = "photo"}) |
                stdexec::then([&](Pbox::KeptPhoto) {
                    raw_there_at_shutdown = std::filesystem::exists(raw_file);
                    // The shutdown starts while the RAW still waits for the storage thread.
                    scope.spawn(rig.storage.shutdown() | stdexec::then([&]() noexcept { shut_down = true; }));
                }));
    rig.thread.runReady();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE_FALSE(raw_there_at_shutdown);
    REQUIRE(shut_down);
    REQUIRE(contentOf(raw_file) == bytesOf("raw"));
    REQUIRE(textOf(folder.event / "uploads.txt") == jpegThenRaw());
}

namespace
{
// Free space the test sets, so it never depends on the disk the test runs on.
struct FakeSpace
{
    std::optional<std::uint64_t> bytes{5'000'000'000};

    Pbox::EventStorageOptions options()
    {
        Pbox::EventStorageOptions options;
        options.measure_space = [this](const std::filesystem::path &) { return bytes; };
        return options;
    }
};
} // namespace

TEST_CASE("free space is measured after a write", "[storage][space]")
{
    const Folder folder;
    FakeSpace space;
    Rig rig{folder.event, space.options()};
    REQUIRE(rig.storage.freeBytes() == 5'000'000'000);
    int calls{0};
    rig.storage.setSpaceObserver([&calls] { ++calls; });
    space.bytes = 1'000'000'000;
    rig.keep("photo");
    // The keep has completed, so a check right after it sees the new value.
    REQUIRE(rig.storage.freeBytes() == 1'000'000'000);
    REQUIRE(calls == 2);
}

TEST_CASE("free space is measured again after a RAW write", "[storage][space]")
{
    const Folder folder;
    FakeSpace space;
    Rig rig{folder.event, space.options()};
    exec::async_scope scope;
    scope.spawn(rig.storage.keep(Pbox::EncodedImage{bytesOf("jpeg")},
                                 rawOf("raw"),
                                 {.session_id = "single", .started = kStart, .part = "photo"}) |
                stdexec::then([&](Pbox::KeptPhoto) {
                    // Only the RAW write is left, so a new value can only come from the measurement after it.
                    space.bytes = 1'000'000'000;
                }));
    rig.thread.runReady();
    stdexec::sync_wait(scope.on_empty());
    REQUIRE(rig.storage.freeBytes() == 1'000'000'000);
}

TEST_CASE("free space is measured on a timer", "[storage][space]")
{
    const Folder folder;
    FakeSpace space;
    Rig rig{folder.event, space.options()};
    int calls{0};
    rig.storage.setSpaceObserver([&calls] { ++calls; });
    space.bytes = 1'000'000'000;
    rig.thread.advanceBy(29s);
    REQUIRE(rig.storage.freeBytes() == 5'000'000'000);
    rig.thread.advanceBy(1s);
    REQUIRE(rig.storage.freeBytes() == 1'000'000'000);
    REQUIRE(calls == 2);
    // Less than 100 MB changes what the box shows, so nobody is told.
    space.bytes = 1'050'000'000;
    rig.thread.advanceBy(30s);
    REQUIRE(rig.storage.freeBytes() == 1'050'000'000);
    REQUIRE(calls == 2);
    space.bytes = std::nullopt;
    rig.thread.advanceBy(30s);
    REQUIRE_FALSE(rig.storage.freeBytes().has_value());
    REQUIRE(calls == 3);
}

TEST_CASE("a cleared space observer is not called", "[storage][space]")
{
    const Folder folder;
    FakeSpace space;
    Rig rig{folder.event, space.options()};
    int calls{0};
    rig.storage.setSpaceObserver([&calls] { ++calls; });
    rig.storage.setSpaceObserver({});
    space.bytes = 1'000'000'000;
    rig.keep("photo");
    space.bytes = 3'000'000'000;
    rig.thread.advanceBy(30s);
    REQUIRE(rig.storage.freeBytes() == 3'000'000'000);
    REQUIRE(calls == 1);
}

TEST_CASE("a new space observer is called at once", "[storage][space]")
{
    const Folder folder;
    FakeSpace space;
    Rig rig{folder.event, space.options()};
    int first{0};
    int second{0};
    rig.storage.setSpaceObserver([&first] { ++first; });
    REQUIRE(first == 1);
    rig.storage.setSpaceObserver([&second] { ++second; });
    REQUIRE(second == 1);
    space.bytes = 1'000'000'000;
    rig.keep("photo");
    // Only the newest observer hears of the change.
    REQUIRE(first == 1);
    REQUIRE(second == 2);
}

TEST_CASE("a failed save tells the space observer", "[storage][space]")
{
    const Folder folder;
    std::filesystem::create_directories(folder.event);
    std::ofstream{folder.event / "photos"} << "not a folder";
    FakeSpace space;
    Rig rig{folder.event, space.options()};
    int calls{0};
    rig.storage.setSpaceObserver([&calls] { ++calls; });
    rig.keep("photo");
    REQUIRE(rig.storage.savesFailing());
    REQUIRE(calls == 2);
}

TEST_CASE("the default measures the folder's file system", "[storage][space]")
{
    const Folder folder;
    std::filesystem::create_directories(folder.event);
    const Pbox::EventStorageOptions options;
    REQUIRE(options.measure_space(folder.event).has_value());
    REQUIRE_FALSE(options.measure_space(folder.event / "missing").has_value());
}

namespace
{
// What a test board heard. The storage delivers on the test's thread, because its thread is a manual one.
struct Heard
{
    struct Delivered
    {
        std::uint64_t channel;
        std::optional<std::vector<Pbox::GuestWarning>> warnings;
    };

    // The newest set. It fails the test when nothing was heard or the last word was a take-back.
    const std::vector<Pbox::GuestWarning> &last() const
    {
        REQUIRE_FALSE(delivered.empty());
        REQUIRE(delivered.back().warnings.has_value());
        return *delivered.back().warnings;
    }

    std::vector<Delivered> delivered;
    Pbox::WarningBoard board{[this](std::uint64_t channel, std::optional<std::vector<Pbox::GuestWarning>> warnings) {
        delivered.push_back({.channel = channel, .warnings = std::move(warnings)});
    }};
};
} // namespace

TEST_CASE("low space raises a notice with the free space", "[storage][warnings]")
{
    const Folder folder;
    FakeSpace space;
    space.bytes = 1'450'000'000;
    Rig rig{folder.event, space.options()};
    Heard heard;
    rig.storage.useWarningChannel(heard.board.open());
    const auto &heard_set = heard.last();
    REQUIRE(heard_set.size() == 1);
    REQUIRE(heard_set.front().id == "storage.low-space");
    REQUIRE(heard_set.front().importance == Pbox::WarningImportance::Notice);
    REQUIRE(heard_set.front().text.context == "EventStorage");
    REQUIRE(heard_set.front().text.values == std::vector<Pbox::WarningValue>{1.4});
}

TEST_CASE("failing saves raise only their warning", "[storage][warnings]")
{
    const Folder folder;
    std::filesystem::create_directories(folder.event);
    std::ofstream{folder.event / "photos"} << "not a folder";
    FakeSpace space;
    space.bytes = 1'000'000'000;
    Rig rig{folder.event, space.options()};
    Heard heard;
    rig.storage.useWarningChannel(heard.board.open());
    rig.keep("photo");
    REQUIRE(heard.last().size() == 1);
    REQUIRE(heard.last().front().id == "storage.saves-failing");
    REQUIRE(heard.last().front().importance == Pbox::WarningImportance::Critical);
}

TEST_CASE("unknown space alone raises nothing", "[storage][warnings]")
{
    const Folder folder;
    FakeSpace space;
    space.bytes = std::nullopt;
    Rig rig{folder.event, space.options()};
    Heard heard;
    rig.storage.useWarningChannel(heard.board.open());
    rig.keep("photo");
    REQUIRE_FALSE(rig.storage.savesFailing());
    REQUIRE(heard.last().empty());
}

TEST_CASE("the set is told only when it changes", "[storage][warnings]")
{
    const Folder folder;
    FakeSpace space;
    space.bytes = 1'500'000'000;
    Rig rig{folder.event, space.options()};
    Heard heard;
    rig.storage.useWarningChannel(heard.board.open());
    REQUIRE(heard.delivered.size() == 1);
    space.bytes = 1'500'000'123;
    rig.keep("photo");
    REQUIRE(heard.delivered.size() == 1);
}

TEST_CASE("a new warning channel hears the set at once", "[storage][warnings]")
{
    const Folder folder;
    FakeSpace space;
    space.bytes = 1'500'000'000;
    Rig rig{folder.event, space.options()};
    Heard heard;
    rig.storage.useWarningChannel(heard.board.open());
    REQUIRE(heard.delivered.size() == 1);
    REQUIRE(heard.last().size() == 1);
}

TEST_CASE("a closed channel hears nothing", "[storage][warnings]")
{
    const Folder folder;
    FakeSpace space;
    Rig rig{folder.event, space.options()};
    Heard heard;
    rig.storage.useWarningChannel(heard.board.open());
    // Taken back and dropped at once, so the storage holds a closed channel now.
    rig.storage.useWarningChannel({});
    REQUIRE(heard.delivered.size() == 2);
    space.bytes = 1'000'000'000;
    rig.keep("photo");
    REQUIRE(heard.delivered.size() == 2);
}

TEST_CASE("handing over a channel returns the old one", "[storage][warnings]")
{
    const Folder folder;
    FakeSpace space;
    space.bytes = 1'500'000'000;
    Rig rig{folder.event, space.options()};
    Heard heard;
    REQUIRE_FALSE(rig.storage.useWarningChannel(heard.board.open()).open());
    const auto first = heard.delivered.back().channel;
    auto old = rig.storage.useWarningChannel(heard.board.open());
    REQUIRE(old.open());
    REQUIRE(heard.delivered.back().channel != first);
    REQUIRE(heard.last().size() == 1);
    old = Pbox::WarningChannel{};
    REQUIRE(heard.delivered.back().channel == first);
    REQUIRE_FALSE(heard.delivered.back().warnings.has_value());
}

TEST_CASE("a storage that has not measured yet leaves the inherited warning", "[storage][warnings]")
{
    const Folder folder;
    FakeSpace space;
    Rig rig{folder.event, space.options(), Rig::Opening::Later};
    Heard heard;
    rig.storage.useWarningChannel(heard.board.open());
    REQUIRE(heard.delivered.empty());
    // The first measurement finds enough space, so the channel is cleared.
    rig.thread.runReady();
    REQUIRE(heard.delivered.size() == 1);
    REQUIRE(heard.last().empty());
}
