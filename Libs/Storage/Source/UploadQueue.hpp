// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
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

struct LoadedQueue
{
    std::vector<QueuedUpload> uploads;
    /// What the log should say about lines that were left out or wait, one sentence each.
    std::vector<std::string> notes;
    /// False when the file exists but cannot be read, so it must not be overwritten.
    bool readable{true};
};

/**
 * Reads the queue file, one "<target>\t<file>" line per upload.
 *
 * A missing file is an empty queue. Lines for files that are gone, and lines
 * that cannot be read, are dropped, so a stale entry never blocks the others.
 * Lines for a target that is not set up right now are kept. A typo in
 * box.json must not cost the copies that still wait for that target.
 */
LoadedQueue loadUploadQueue(const std::filesystem::path &queue_file,
                            const std::filesystem::path &event_folder,
                            const std::set<std::string> &targets);

/// Replaces the queue file atomically. Throws std::filesystem::filesystem_error.
void saveUploadQueue(const std::filesystem::path &queue_file, const std::vector<QueuedUpload> &uploads);
} // namespace Pbox
