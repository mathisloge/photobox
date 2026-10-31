// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <string_view>

namespace Pbox
{
/**
 * Replaces a file so that a power cut leaves either the old or the new content.
 *
 * The content goes to "<name>.tmp" first, is flushed to the disk and then
 * renamed over the file. Throws std::filesystem::filesystem_error, and the old
 * file stays as it was.
 */
void writeFileAtomically(const std::filesystem::path &file, std::string_view content);

/// Flushes a folder's entries to the disk, so a new file or folder in it survives a power cut. Best effort.
void syncFolder(const std::filesystem::path &folder) noexcept;
} // namespace Pbox
