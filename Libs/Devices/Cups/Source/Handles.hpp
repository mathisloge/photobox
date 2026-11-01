// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <memory>
#include <string>
#include <cups/cups.h>

/**
 * @file
 * Owners for the libcups objects, so every path out of a CUPS call frees them.
 */

namespace Pbox::Cups
{
struct DestDeleter
{
    void operator()(cups_dest_t *dest) const noexcept
    {
        cupsFreeDests(1, dest);
    }
};
using Dest = std::unique_ptr<cups_dest_t, DestDeleter>;

struct DestInfoDeleter
{
    void operator()(cups_dinfo_t *info) const noexcept
    {
        cupsFreeDestInfo(info);
    }
};
using DestInfo = std::unique_ptr<cups_dinfo_t, DestInfoDeleter>;

struct HttpDeleter
{
    void operator()(http_t *http) const noexcept
    {
        httpClose(http);
    }
};
using Http = std::unique_ptr<http_t, HttpDeleter>;

struct IppDeleter
{
    void operator()(ipp_t *ipp) const noexcept
    {
        ippDelete(ipp);
    }
};
using Ipp = std::unique_ptr<ipp_t, IppDeleter>;

/// The option array libcups builds up with cupsAddOption.
class Options
{
  public:
    Options() = default;
    Options(const Options &) = delete;
    Options &operator=(const Options &) = delete;
    Options(Options &&) = delete;
    Options &operator=(Options &&) = delete;
    ~Options()
    {
        cupsFreeOptions(count_, options_);
    }

    void add(const std::string &name, const std::string &value)
    {
        count_ = cupsAddOption(name.c_str(), value.c_str(), count_, &options_);
    }

    /// For libcups calls that add options themselves. The count and the list stay owned here.
    int *countSlot() noexcept
    {
        return &count_;
    }

    cups_option_t **listSlot() noexcept
    {
        return &options_;
    }

    int count() const noexcept
    {
        return count_;
    }

    cups_option_t *get() const noexcept
    {
        return options_;
    }

  private:
    int count_{0};
    cups_option_t *options_{nullptr};
};
} // namespace Pbox::Cups
