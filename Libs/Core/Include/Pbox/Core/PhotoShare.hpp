// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
#include "DeviceSenders.hpp"

namespace Pbox
{
/// A page guests open on their phone, and the link its QR code holds.
struct SharePage
{
    std::string id;
    std::string url;
    bool operator==(const SharePage &) const = default;
};

/**
 * Hands guests their photos on their phone.
 *
 * Each session gets a page of its own, and every photo it keeps is added to
 * that page. Every call is fast and safe from any thread.
 */
class PhotoShare
{
  public:
    PhotoShare() = default;
    PhotoShare(const PhotoShare &) = delete;
    PhotoShare &operator=(const PhotoShare &) = delete;
    PhotoShare(PhotoShare &&) = delete;
    PhotoShare &operator=(PhotoShare &&) = delete;
    virtual ~PhotoShare() = default;

    /// A new page with no files yet, under a link nobody can guess.
    virtual SharePage newPage() = 0;
    /// Adds a kept file, relative to the event folder, to the page.
    virtual void add(const std::string &page_id, std::string file) = 0;
    /**
     * Must complete before the share is destroyed. No other call is allowed afterwards.
     *
     * The stop is asked for as soon as this is called, so several devices can stop together.
     */
    virtual ShutdownSender shutdown() = 0;
};
} // namespace Pbox
