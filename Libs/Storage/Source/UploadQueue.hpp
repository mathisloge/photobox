// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <istream>
#include <set>
#include <string>
#include <vector>

namespace Pbox
{
/// One photo that still has to reach one target.
struct QueuedUpload
{
    std::string target;
    /// Relative to the event folder, such as "photos/x.jpg", so the folder can move.
    std::string file;
    bool operator==(const QueuedUpload &) const = default;
};

/// Whether a queued photo is really gone. A glitch on a stick does not count, because the photo may still be there.
bool photoIsGone(const std::filesystem::path &file);

struct LoadedQueue
{
    std::vector<QueuedUpload> uploads;
    /// What the log should say about lines that were left out or wait, one sentence each.
    std::vector<std::string> notes;
    /// False when the file exists but cannot be read, so it must not be overwritten.
    bool readable{true};
    /// How many lines were dropped because their target is in forget.
    std::size_t forgotten{0};
};

/**
 * Reads the queue file, one "<target>\t<file>" line per upload.
 *
 * A missing file is an empty queue. Lines for files that are gone, and lines
 * that cannot be read, are dropped, so a stale entry never blocks the others.
 * Lines for a target that is not set up right now are kept. A typo in
 * box.json must not cost the copies that still wait for that target.
 * Lines for a target in forget are dropped, because the admin removed it.
 */
LoadedQueue loadUploadQueue(const std::filesystem::path &queue_file,
                            const std::filesystem::path &event_folder,
                            const std::set<std::string> &targets,
                            const std::set<std::string> &forget = {});

/**
 * Reads the lines of a queue that is open already.
 *
 * A read error keeps the lines read so far and marks the queue unreadable, so
 * the lines behind the error are not overwritten.
 */
LoadedQueue readUploadQueue(std::istream &in,
                            const std::filesystem::path &event_folder,
                            const std::set<std::string> &targets,
                            const std::set<std::string> &forget = {});

/// Replaces the queue file atomically. Throws std::filesystem::filesystem_error.
void saveUploadQueue(const std::filesystem::path &queue_file, const std::vector<QueuedUpload> &uploads);
} // namespace Pbox
