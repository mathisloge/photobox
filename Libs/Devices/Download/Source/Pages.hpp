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

/**
 * The pages and their files, remembered in "downloads.txt" in the event folder.
 *
 * Each added file is appended as a line and flushed, so a power cut costs one
 * photo at most. The file is never rewritten. Not thread-safe.
 */
class Pages
{
  public:
    explicit Pages(const std::filesystem::path &event_folder);

    /// False when the id or the file is refused. A file that cannot be remembered still counts until the next start.
    bool add(const std::string &id, std::string file);
    /// The files with the newest first, then the rest in the order they were added. Nothing for an unknown page.
    std::optional<std::vector<std::string>> files(const std::string &id) const;

  private:
    std::filesystem::path file_;
    std::map<std::string, std::vector<std::string>> pages_;
};

/// A photo on a page, with the number its link uses.
struct PagePhoto
{
    std::size_t number{0};
    std::string file;
};

/// The page a guest sees, with every text and file name escaped.
std::string pageHtml(const std::string &id, std::span<const PagePhoto> photos, const DownloadTexts &texts);
/// The one page for everything that does not exist, so a guessed link learns nothing.
std::string notFoundHtml(const DownloadTexts &texts);
} // namespace Pbox::Download
