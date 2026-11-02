// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Files/AtomicFile.hpp"
#include <cerrno>
#include <cstdio>
#include <system_error>
#include <fcntl.h>
#include <unistd.h>

namespace Pbox
{
namespace
{
[[noreturn]] void fail(const char *what, const std::filesystem::path &path)
{
    // Saved first, because building the exception may change errno.
    const std::error_code error{errno, std::generic_category()};
    throw std::filesystem::filesystem_error{what, path, error};
}

class Descriptor
{
  public:
    explicit Descriptor(int fd)
        : fd_{fd}
    {}
    Descriptor(const Descriptor &) = delete;
    Descriptor &operator=(const Descriptor &) = delete;
    Descriptor(Descriptor &&) = delete;
    Descriptor &operator=(Descriptor &&) = delete;
    ~Descriptor()
    {
        if (fd_ >= 0)
        {
            ::close(fd_);
        }
    }

    int get() const noexcept
    {
        return fd_;
    }

    /// Closing can report a late write error, so it is checked where the data matters.
    int close() noexcept
    {
        const int result = ::close(fd_);
        fd_ = -1;
        return result;
    }

  private:
    int fd_;
};

void writeAll(const Descriptor &file, std::string_view content, const std::filesystem::path &path)
{
    while (not content.empty())
    {
        const auto written = ::write(file.get(), content.data(), content.size());
        if (written < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            fail("Could not write the file", path);
        }
        content.remove_prefix(static_cast<std::size_t>(written));
    }
}
} // namespace

void writeFileAtomically(const std::filesystem::path &file,
                         std::span<const std::byte> content,
                         std::filesystem::perms permissions)
{
    writeFileAtomically(
        file, std::string_view{reinterpret_cast<const char *>(content.data()), content.size()}, permissions);
}

void writeFileAtomically(const std::filesystem::path &file,
                         std::string_view content,
                         std::filesystem::perms permissions)
{
    auto temp = file;
    temp += ".tmp";
    {
        // A temp file left over from a crash would keep its old permissions, so it never gets reused.
        std::error_code stale;
        std::filesystem::remove(temp, stale);
        if (stale)
        {
            throw std::filesystem::filesystem_error{"Could not remove an old temp file", temp, stale};
        }
        Descriptor out{::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, static_cast<mode_t>(permissions))};
        if (out.get() < 0)
        {
            fail("Could not create the file", temp);
        }
        try
        {
            writeAll(out, content, temp);
            if (::fsync(out.get()) != 0)
            {
                fail("Could not save the file to the disk", temp);
            }
            if (out.close() != 0)
            {
                fail("Could not finish the file", temp);
            }
        }
        catch (...)
        {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            throw;
        }
    }
    if (std::rename(temp.c_str(), file.c_str()) != 0)
    {
        const int error = errno;
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        throw std::filesystem::filesystem_error{
            "Could not replace the file", file, std::error_code{error, std::generic_category()}};
    }
    syncFolder(file.has_parent_path() ? file.parent_path() : std::filesystem::path{"."});
}

void syncFile(const std::filesystem::path &file) noexcept
{
    const Descriptor descriptor{::open(file.c_str(), O_RDONLY | O_CLOEXEC)};
    if (descriptor.get() >= 0)
    {
        ::fsync(descriptor.get());
    }
}

void syncFolder(const std::filesystem::path &folder) noexcept
{
    // The new content is complete on the disk already, so this only makes the
    // rename itself survive a power cut. A failure cannot undo the write and
    // is not reported as one.
    const Descriptor directory{::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)};
    if (directory.get() >= 0)
    {
        ::fsync(directory.get());
    }
}
} // namespace Pbox
