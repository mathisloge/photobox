// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <Pbox/Core/PhotoShare.hpp>

namespace Pbox
{
/// What the page says to guests. The defaults are German, like the guest screens.
struct DownloadTexts
{
    std::string title{"Deine Fotos"};
    std::string save{"Speichern"};
    std::string not_found{"Diese Seite gibt es nicht. Scanne den Code an der Fotobox noch einmal."};
};

/// How the download server is reached and how it treats phones.
struct DownloadServerOptions
{
    /// The event whose photos are served. Pages are remembered in its "downloads.txt".
    std::filesystem::path event_folder{};
    /// What phones open, such as "http://192.168.4.1:8080", without a trailing "/".
    std::string address{};
    /// 0 picks a free port, which only tests want.
    unsigned short port{8080};
    /// One connection more than this is turned away at once, so a crowd never starves the box.
    /// Each phone opens several connections for a page's photos, so this leaves room for about ten.
    std::size_t max_connections{64};
    /// A connection's first request must arrive within this, and an answer must make progress within it,
    /// so a phone that walked out of range is dropped.
    std::chrono::milliseconds idle_timeout{15'000};
    /// How long a connection may wait for its next request. Short, because each phone keeps several open.
    std::chrono::milliseconds keep_alive_timeout{4'000};
    /// The words on the page.
    DownloadTexts texts{};
};

/**
 * Serves each session's photos to guests' phones.
 *
 * Every page lives under a link nobody can guess, and only the files added to
 * a page are ever served. Pages are remembered in the event folder, so links
 * still work after a restart. Everything runs on the server's own thread.
 */
class DownloadServer final : public PhotoShare
{
  public:
    /// Starts listening at once. Throws std::system_error when the port cannot be used.
    explicit DownloadServer(DownloadServerOptions options);
    DownloadServer(const DownloadServer &) = delete;
    DownloadServer &operator=(const DownloadServer &) = delete;
    DownloadServer(DownloadServer &&) = delete;
    DownloadServer &operator=(DownloadServer &&) = delete;
    /// Terminates unless shutdown() has completed, because server work would outlive the server.
    ~DownloadServer() override;

    SharePage newPage() override;
    void add(const std::string &page_id, std::string file) override;
    ShutdownSender shutdown() override;

    /// The port it listens on, which tests need after asking for any free one.
    unsigned short port() const noexcept;

  private:
    struct Impl;
    static std::unique_ptr<Impl> listen(DownloadServerOptions options);

    std::unique_ptr<Impl> impl_;
};
} // namespace Pbox
