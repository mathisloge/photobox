// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TempDir.hpp"
#include <cerrno>
#include <cstdlib>
#include <string>
#include <system_error>

namespace Pbox::Testing
{
TempDir::TempDir()
{
    std::string pattern = (std::filesystem::temp_directory_path() / "pbox-test-XXXXXX").string();
    // mkdtemp picks a name no other test run can be using.
    if (mkdtemp(pattern.data()) == nullptr)
    {
        const std::error_code error{errno, std::generic_category()};
        throw std::filesystem::filesystem_error{"Could not create a temporary folder", pattern, error};
    }
    path_ = pattern;
}

TempDir::~TempDir()
{
    std::error_code ignored;
    std::filesystem::permissions(path_, std::filesystem::perms::owner_all, std::filesystem::perm_options::add, ignored);
    // Advanced with error codes, because a throwing iterator would end the test run from a destructor.
    std::filesystem::recursive_directory_iterator it{
        path_, std::filesystem::directory_options::skip_permission_denied, ignored};
    for (; not ignored and it != std::filesystem::recursive_directory_iterator{}; it.increment(ignored))
    {
        if (it->is_directory(ignored))
        {
            std::filesystem::permissions(
                it->path(), std::filesystem::perms::owner_all, std::filesystem::perm_options::add, ignored);
        }
    }
    ignored.clear();
    std::filesystem::remove_all(path_, ignored);
}

const std::filesystem::path &TempDir::path() const noexcept
{
    return path_;
}
} // namespace Pbox::Testing
