// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <map>
#include <string>
#include <vector>
#include <Pbox/Core/PhotoShare.hpp>

namespace Pbox::Testing
{
/**
 * A share that only records its pages and their files.
 *
 * Pages are "page-1", "page-2" and so on, at "http://box/d/<id>/". Like the
 * other test devices it must only be used from the test's thread.
 */
class TestShare final : public PhotoShare
{
  public:
    SharePage newPage() override;
    void add(const std::string &page_id, std::string file) override;
    ShutdownSender shutdown() override;

    const std::vector<SharePage> &pages() const noexcept;
    /// The files of one page, in the order they were added.
    std::vector<std::string> files(const std::string &page_id) const;

  private:
    std::vector<SharePage> pages_;
    std::map<std::string, std::vector<std::string>> files_;
};
} // namespace Pbox::Testing
