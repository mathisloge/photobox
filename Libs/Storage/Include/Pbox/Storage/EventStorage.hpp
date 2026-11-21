// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <Pbox/Core/GuestWarning.hpp>
#include <Pbox/Core/PhotoStorage.hpp>
#include <Pbox/Core/Scheduler.hpp>
#include <Pbox/Core/StorageTarget.hpp>
#include <exec/async_scope.hpp>
#include <stdexec/execution.hpp>

namespace Pbox
{
namespace Detail
{
struct PendingKeep;
}

/// The free bytes of the file system the folder lies on, or nothing when it cannot tell.
std::optional<std::uint64_t> measureFreeSpace(const std::filesystem::path &folder);

struct EventStorageOptions
{
    std::filesystem::path event_folder;
    /// Names the event's folder on every target.
    std::string event_id;
    /// How long a target waits after its first failure. Every further failure doubles it.
    std::chrono::seconds first_retry{10};
    /// The longest wait between two tries, so a target that is back is found soon.
    std::chrono::seconds max_retry{600};
    /// How often the free space is measured besides after every write, so a disk filled from elsewhere is noticed.
    std::chrono::seconds space_check{30};
    /// Measures the free space of the event folder. Tests put a fake one here.
    std::function<std::optional<std::uint64_t>(const std::filesystem::path &)> measure_space{measureFreeSpace};
};

/**
 * Drops the waiting uploads of removed targets from an event.
 *
 * A later target may get a removed target's id, and it must not receive old
 * photos then. The photos stay in the event folder. A queue that cannot be
 * read stays as it is. No storage may be open on the event, because it holds
 * the queue itself and would write it back.
 */
void forgetUploads(const std::filesystem::path &event_folder, const std::vector<std::string> &targets);

/// A target and the name the upload queue knows it by.
using NamedTarget = std::pair<std::string, std::unique_ptr<StorageTarget>>;

/**
 * Keeps an event's photos in its folder and copies them to every target.
 *
 * The event folder is the one that counts. A photo is written there first and
 * then queued for every target in "uploads.txt", which survives a restart.
 * Each target gets one upload at a time, in the order the photos were kept,
 * and waits longer after every failure, so a target that is offline never
 * holds up guests or the other targets.
 *
 * Everything runs on the storage thread, where file writes may block. It
 * measures the free space there as well, after every write and every
 * space_check, and tells its space observer when the shown value changed.
 */
class EventStorage final : public PhotoStorage
{
  public:
    EventStorage(ExecutorScheduler storage_thread, EventStorageOptions options, std::vector<NamedTarget> targets);
    EventStorage(const EventStorage &) = delete;
    EventStorage &operator=(const EventStorage &) = delete;
    EventStorage(EventStorage &&) = delete;
    EventStorage &operator=(EventStorage &&) = delete;
    /// Terminates unless shutdown() has completed, because storage work would outlive the storage.
    ~EventStorage() override;

    KeepSender keep(EncodedImage image, std::optional<RawPhoto> raw, PhotoName name) override;

    /**
     * Finishes photos being written, stops the uploads and shuts the targets down.
     *
     * The stop is requested when this is called. Uploads that did not finish
     * stay in the queue for the next start. No other call is allowed
     * afterwards.
     */
    ShutdownSender shutdown() override;

    /// How many uploads wait for each target. Safe to call from any thread.
    std::map<std::string, std::size_t> backlog() const override;

    /// Whether the newest photo could not be written. Safe to call from any thread.
    bool savesFailing() const override;

    /// Queues every photo in the event folder for this target, on the storage thread. Safe to call from any thread.
    void resend(std::string target_id) override;

    std::optional<std::uint64_t> freeBytes() const override;

    /// The observer is called under the lock this takes, so it must only hand the news on and never block.
    void setSpaceObserver(SpaceObserver observer) override;

    /**
     * Raises storage.saves-failing, or else storage.low-space.
     *
     * Before its first measurement it publishes nothing into a new channel, so
     * a warning the channel shows stays until the storage knows better. It
     * publishes under a lock, so a delivery must only hand the news on.
     */
    WarningChannel useWarningChannel(WarningChannel channel) override;

  private:
    friend struct Detail::PendingKeep;

    struct Target
    {
        std::string id;
        std::unique_ptr<StorageTarget> target;
        bool running{false};
    };

    /// Runs the keep in the storage's scope, so shutdown waits for it.
    void spawnKeep(Detail::PendingKeep &keep);
    void open();
    /// What a keep wrote, and where its RAW goes.
    struct Written
    {
        /// The JPEG relative to the event folder, or nothing when it could not be written.
        std::optional<std::string> jpeg;
        /// The full path for the RAW, under the JPEG's stem. It is nothing without a RAW or without a written JPEG.
        std::optional<std::filesystem::path> raw_file;
    };
    /// Writes the JPEG and picks the RAW's name with it, so both share one free stem.
    Written writeJpeg(const EncodedImage &image, const std::optional<RawPhoto> &raw, const PhotoName &name);
    /// Writes the RAW in the storage's scope once its keep has completed, so the guest's photo never waits for it.
    void spawnRawWrite(RawPhoto raw, std::filesystem::path file);
    /// Writes the RAW and queues it after its JPEG. A failure is only logged, and savesFailing() stays as it was.
    void writeRaw(const RawPhoto &raw, const std::filesystem::path &file);
    void queue(const std::string &file);
    void queueEverything(const std::string &target_id);
    void save();
    void startIdleTargets();
    stdexec::task<void> runTarget(Target &target);
    stdexec::task<void> shutDownTargets();
    void updateBacklog();
    /// Tells the space observer when the free space in steps of kFreeSpaceStep or savesFailing() changed.
    void measureSpace();
    /// Replaces the warning set and publishes it when it changed.
    void updateWarnings(std::optional<std::uint64_t> measured);
    stdexec::task<void> watchSpace();

    /// What the space observer last heard of.
    struct SpaceReport
    {
        std::optional<std::uint64_t> free_steps;
        bool saves_failing{false};
        bool operator==(const SpaceReport &) const = default;
    };

    ExecutorScheduler storage_thread_;
    EventStorageOptions options_;
    std::vector<Target> targets_;
    // In the order the photos were kept. Lines for a target that is not set up just wait here.
    std::vector<std::pair<std::string, std::string>> queue_;
    bool queue_readable_{true};
    mutable std::mutex backlog_mutex_;
    std::map<std::string, std::size_t> backlog_;
    std::atomic_bool shut_down_{false};
    std::atomic_bool saves_failing_{false};
    mutable std::mutex free_bytes_mutex_;
    std::optional<std::uint64_t> free_bytes_;
    // Only touched on the storage thread.
    std::optional<SpaceReport> reported_;
    // The observer is called under this lock, so once a new observer is set the old one is not running any more.
    std::mutex space_observer_mutex_;
    SpaceObserver space_observer_;
    // The set and its channel share this lock, so a new channel gets the set at once and one taken back never hears a
    // later set.
    std::mutex warning_mutex_;
    // Nothing until the first measurement.
    std::optional<std::vector<GuestWarning>> warnings_;
    WarningChannel warning_channel_;
    exec::async_scope scope_;
};
} // namespace Pbox
