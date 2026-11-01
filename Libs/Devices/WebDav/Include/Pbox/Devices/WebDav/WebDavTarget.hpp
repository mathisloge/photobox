// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <Pbox/Core/StorageTarget.hpp>

namespace Pbox
{
/// Where a WebDAV target uploads and how it logs in.
struct WebDavOptions
{
    /// The full address of the folder uploads go into. It must exist.
    std::string url;
    /// Sent with HTTP Basic authentication, so https keeps it private on the way.
    std::string user;
    /// For Nextcloud an app password, which can be revoked without touching the account.
    std::string password;
    /// Trusts this certificate authority instead of the system's, for a server with its own certificate.
    std::optional<std::filesystem::path> ca_file{};
    /// How long each step of an upload may take, such as connecting or sending the photo.
    std::chrono::seconds timeout{30};
};

/**
 * Copies photos into a WebDAV folder, such as one in Nextcloud.
 *
 * Each upload makes its own connection and creates the event's folder the
 * first time it is used. The network work runs on the target's own thread. A
 * stop cancels the step that is running, so it ends at once. A name lookup
 * cannot be cancelled, so a stop only ends the wait for it. The lookup then
 * finishes in the target's own scope, and shutdown waits for it.
 */
class WebDavTarget final : public StorageTarget
{
  public:
    /// Throws std::invalid_argument for an address it cannot use or a certificate file it cannot read.
    explicit WebDavTarget(WebDavOptions options);
    WebDavTarget(const WebDavTarget &) = delete;
    WebDavTarget &operator=(const WebDavTarget &) = delete;
    WebDavTarget(WebDavTarget &&) = delete;
    WebDavTarget &operator=(WebDavTarget &&) = delete;
    /// Terminates unless shutdown() has completed, because uploads would outlive the target.
    ~WebDavTarget() override;

    UploadSender upload(Upload upload) override;
    ShutdownSender shutdown() override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace Pbox
