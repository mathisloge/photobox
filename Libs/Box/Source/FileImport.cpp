// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/FileImport.hpp"
#include <format>
#include <system_error>

namespace Pbox
{
namespace fs = std::filesystem;

namespace
{
// "a.svg" stays as it is, then "a-2.svg", "a-3.svg" and so on until one is free.
fs::path freeName(const fs::path &into, const fs::path &name)
{
    if (not fs::exists(into / name))
    {
        return name;
    }
    for (int number = 2;; ++number)
    {
        const fs::path candidate{std::format("{}-{}{}", name.stem().string(), number, name.extension().string())};
        if (not fs::exists(into / candidate))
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
        return std::unexpected(error ? error.message() : std::string{"is no file"});
    }
    fs::create_directories(into, error);
    if (error)
    {
        return std::unexpected(error.message());
    }
    const auto name = freeName(into, source.filename());
    const auto temporary = into / std::format(".{}.tmp", name.string());
    fs::copy_file(source, temporary, fs::copy_options::overwrite_existing, error);
    if (not error)
    {
        fs::rename(temporary, into / name, error);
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
