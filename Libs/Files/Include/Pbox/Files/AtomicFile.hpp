// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstddef>
#include <filesystem>
#include <span>
#include <string_view>

namespace Pbox
{
/// Readable for everyone and writable for its owner, as a new file usually is.
inline constexpr auto kSharedFile = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write |
                                    std::filesystem::perms::group_read | std::filesystem::perms::others_read;
/// Readable and writable only for its owner, for a file that holds passwords.
inline constexpr auto kPrivateFile = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;

/**
 * Replaces a file so that a power cut leaves either the old or the new content.
 *
 * The content goes to "<name>.tmp" first, is flushed to the disk and then
 * renamed over the file. The file gets the given permissions, less what the
 * umask takes away, whatever the old one had. Throws
 * std::filesystem::filesystem_error, and the old file stays as it was. Only
 * one writer may write a file at a time.
 */
void writeFileAtomically(const std::filesystem::path &file,
                         std::string_view content,
                         std::filesystem::perms permissions = kSharedFile);
/// The same for binary content, such as a photo.
void writeFileAtomically(const std::filesystem::path &file,
                         std::span<const std::byte> content,
                         std::filesystem::perms permissions = kSharedFile);

/// Flushes a file's content to the disk, for one that is not written with writeFileAtomically(). Best effort.
void syncFile(const std::filesystem::path &file) noexcept;

/// Flushes a folder's entries to the disk, so a new file or folder in it survives a power cut. Best effort.
void syncFolder(const std::filesystem::path &folder) noexcept;
} // namespace Pbox
