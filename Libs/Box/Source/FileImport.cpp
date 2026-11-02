// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/FileImport.hpp"
#include <format>
#include <system_error>
#include <Pbox/Files/AtomicFile.hpp>

namespace Pbox
{
namespace fs = std::filesystem;

namespace
{
// "a.svg" stays as it is, then "a-2.svg", "a-3.svg" and so on until one is free. A folder that cannot be checked
// gives its reason, so nothing is written there blindly.
std::expected<fs::path, std::string> freeName(const fs::path &into, const fs::path &name)
{
    for (int number = 1;; ++number)
    {
        fs::path candidate = name;
        if (number > 1)
        {
            candidate = std::format("{}-{}{}", name.stem().string(), number, name.extension().string());
        }
        std::error_code error;
        const bool taken = fs::exists(into / candidate, error);
        if (error)
        {
            return std::unexpected(error.message());
        }
        if (not taken)
        {
            return candidate;
        }
    }
}
} // namespace

std::expected<fs::path, std::string> importFile(const fs::path &source, const fs::path &into)
{
    std::error_code error;
    if (not fs::is_regular_file(source, error))
    {
        return std::unexpected(error ? error.message() : std::string{"is not a regular file"});
    }
    fs::create_directories(into, error);
    if (error)
    {
        return std::unexpected(error.message());
    }
    const auto free = freeName(into, source.filename());
    if (not free)
    {
        return std::unexpected(free.error());
    }
    const auto &name = *free;
    const auto temporary = into / std::format(".{}.tmp", name.string());
    fs::copy_file(source, temporary, fs::copy_options::overwrite_existing, error);
    if (not error)
    {
        // A file from a FAT stick comes with every right for everyone, and a certificate must not be readable by
        // all. A folder that cannot keep rights, like a stick of its own, is no problem.
        std::error_code ignored;
        fs::permissions(temporary, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ignored);
        // box.json may name this file right after, so it must not come back empty after a power cut.
        syncFile(temporary);
        // Only the settings thread writes here, so nothing takes the free name between the check and the rename.
        fs::rename(temporary, into / name, error);
        syncFolder(into);
    }
    if (error)
    {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        return std::unexpected(error.message());
    }
    return name;
}
} // namespace Pbox
