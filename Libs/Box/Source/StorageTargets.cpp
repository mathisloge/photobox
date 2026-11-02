// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "StorageTargets.hpp"
#include <array>
#include <exception>
#include <memory>
#include <string>
#include <Pbox/Devices/WebDav/WebDavTarget.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(storage_targets);

namespace Pbox
{
namespace
{
/// A built target and where it uploads to, for the log.
struct BuiltTarget
{
    std::unique_ptr<StorageTarget> target;
    std::string where;
};

/// Builds a target from an entry of its own kind. Entries of other kinds give no target.
using TargetKind = BuiltTarget (*)(const StorageTargetSettings &settings, const std::filesystem::path &data_folder);

BuiltTarget webdav(const StorageTargetSettings &settings, const std::filesystem::path &data_folder)
{
    if (not settings.webdav.has_value())
    {
        return {};
    }
    const auto &webdav = *settings.webdav;
    return {.target = std::make_unique<WebDavTarget>(webDavOptionsFrom(webdav, data_folder)), .where = webdav.url};
}

// A new kind of target adds its settings and one function here.
constexpr std::array<TargetKind, 1> kTargetKinds{&webdav};
} // namespace

WebDavOptions webDavOptionsFrom(const WebDavSettings &settings, const std::filesystem::path &data_folder)
{
    WebDavOptions options{.url = settings.url, .user = settings.user, .password = settings.password};
    if (settings.ca_file.has_value())
    {
        options.ca_file = data_folder / *settings.ca_file;
    }
    return options;
}

std::vector<NamedTarget> makeStorageTargets(const std::vector<StorageTargetSettings> &settings,
                                            const std::filesystem::path &data_folder,
                                            std::vector<DeviceStatus> &left_out)
{
    std::vector<NamedTarget> targets;
    for (const auto &entry : settings)
    {
        const auto before = targets.size() + left_out.size();
        for (const auto kind : kTargetKinds)
        {
            try
            {
                auto built = kind(entry, data_folder);
                if (built.target != nullptr)
                {
                    LOG_INFO(logger_storage_targets(), "Uploading to {} ({})", entry.id, built.where);
                    targets.emplace_back(entry.id, std::move(built.target));
                }
            }
            catch (const std::exception &error)
            {
                LOG_WARNING(logger_storage_targets(),
                            "Settings: the storage target {} is left out: {}",
                            entry.id,
                            error.what());
                left_out.push_back({.name = entry.id,
                                    .kind = DeviceKind::StorageTarget,
                                    .health = DeviceHealth::Error,
                                    .detail = error.what()});
            }
        }
        // An entry no kind could use would otherwise vanish, and the status page would call it fine.
        if (targets.size() + left_out.size() == before)
        {
            LOG_WARNING(logger_storage_targets(), "Settings: the storage target {} names no kind of storage", entry.id);
            left_out.push_back({.name = entry.id,
                                .kind = DeviceKind::StorageTarget,
                                .health = DeviceHealth::Error,
                                .detail = "names no kind of storage"});
        }
    }
    return targets;
}
} // namespace Pbox
