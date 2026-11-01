// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Testing/TestShare.hpp"
#include <format>
#include <utility>

namespace Pbox::Testing
{
SharePage TestShare::newPage()
{
    auto id = std::format("page-{}", pages_.size() + 1);
    auto url = std::format("http://box/d/{}/", id);
    return pages_.emplace_back(SharePage{.id = std::move(id), .url = std::move(url)});
}

void TestShare::add(const std::string &page_id, std::string file)
{
    files_[page_id].push_back(std::move(file));
}

ShutdownSender TestShare::shutdown()
{
    return stdexec::just();
}

const std::vector<SharePage> &TestShare::pages() const noexcept
{
    return pages_;
}

std::vector<std::string> TestShare::files(const std::string &page_id) const
{
    const auto it = files_.find(page_id);
    if (it == files_.end())
    {
        return {};
    }
    return it->second;
}
} // namespace Pbox::Testing
