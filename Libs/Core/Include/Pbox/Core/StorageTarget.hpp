// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <exception>
#include <filesystem>
#include <string>
#include <exec/any_sender_of.hpp>
#include <stdexec/execution.hpp>
#include "DeviceSenders.hpp"

namespace Pbox
{
/// One photo to copy to a target.
struct Upload
{
    /// The photo on the box, read while it uploads, so it is never held in memory as a whole.
    std::filesystem::path file;
    /// Where it goes on the target, as "<event id>/<file name>".
    std::string remote_path;
};

using UploadSender =
    exec::any_sender<exec::any_receiver<stdexec::completion_signatures<stdexec::set_value_t(),
                                                                       stdexec::set_error_t(std::exception_ptr),
                                                                       stdexec::set_stopped_t()>,
                                        StopQuery>>;

/**
 * A place besides the event folder that gets a copy of every photo.
 *
 * Adding a new kind of target means writing one class. Implementations must
 * keep these promises, because the upload queue and shutdown rely on them:
 * - A stop request completes the upload promptly with set_stopped. Work that
 *   is already running is left to finish inside the target's own async scope.
 * - upload() may throw instead of returning a sender. The caller treats that
 *   like a failed upload.
 * - shutdown() must complete before the target is destroyed.
 */
class StorageTarget
{
  public:
    StorageTarget() = default;
    StorageTarget(const StorageTarget &) = delete;
    StorageTarget &operator=(const StorageTarget &) = delete;
    StorageTarget(StorageTarget &&) = delete;
    StorageTarget &operator=(StorageTarget &&) = delete;
    virtual ~StorageTarget() = default;

    virtual UploadSender upload(Upload upload) = 0;
    virtual ShutdownSender shutdown() = 0;
};
} // namespace Pbox
