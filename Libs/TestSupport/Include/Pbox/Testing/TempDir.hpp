// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>

namespace Pbox::Testing
{
/// A fresh, empty folder for one test, removed again afterwards.
class TempDir
{
  public:
    TempDir();
    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
    TempDir(TempDir &&) = delete;
    TempDir &operator=(TempDir &&) = delete;
    /// Also removes folders a test made read-only.
    ~TempDir();

    const std::filesystem::path &path() const noexcept;

  private:
    std::filesystem::path path_;
};
} // namespace Pbox::Testing
