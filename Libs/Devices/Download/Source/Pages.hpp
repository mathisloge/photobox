// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "Pbox/Devices/Download/DownloadServer.hpp"

namespace Pbox::Download
{
/// 32 lowercase hex digits, as newPage() makes them.
bool isPageId(std::string_view id);

/// Only "photos/<name>.jpg" with letters, digits, "-" and "_" in the name, so nothing else in the folder gets out.
bool isSafePhoto(std::string_view file);

/// A photo on a page, with the number its link uses.
struct PagePhoto
{
    /// Counted from 1 in the order the photos were added, so a link never changes its photo.
    std::size_t number{0};
    std::string file;
    bool operator==(const PagePhoto &) const = default;
};

/**
 * The pages and their files, remembered in "downloads.txt" in the event folder.
 *
 * Each added file is appended as a line and synced to the disk, so a power cut
 * costs one photo at most. The sync holds up the caller for as long as the
 * disk takes. The file is never rewritten. Not thread-safe.
 */
class Pages
{
  public:
    explicit Pages(const std::filesystem::path &event_folder);

    /// False when the id or the file is refused. A file that cannot be remembered still counts until the next start.
    bool add(const std::string &id, std::string file);
    /// The photos with the newest first, then the rest in the order they were added. Nothing for an unknown page.
    std::optional<std::vector<PagePhoto>> photos(const std::string &id) const;
    /// The file a link's number names, or nothing.
    std::optional<std::string> photo(const std::string &id, std::size_t number) const;

  private:
    void append(const std::string &line);

    std::filesystem::path file_;
    // A power cut can leave the last line cut short, so the next one must start on a line of its own.
    bool needs_line_break_{false};
    std::map<std::string, std::vector<std::string>> pages_;
};

/// The page a guest sees, with every text and file name escaped.
std::string pageHtml(const std::string &id, std::span<const PagePhoto> photos, const DownloadTexts &texts);
/// The one page for everything that does not exist, so a guessed link learns nothing.
std::string notFoundHtml(const DownloadTexts &texts);
} // namespace Pbox::Download
