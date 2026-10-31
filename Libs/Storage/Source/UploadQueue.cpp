// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "UploadQueue.hpp"
#include <format>
#include <fstream>
#include <Pbox/Files/AtomicFile.hpp>

namespace Pbox
{
LoadedQueue loadUploadQueue(const std::filesystem::path &queue_file,
                            const std::filesystem::path &event_folder,
                            const std::set<std::string> &targets)
{
    LoadedQueue queue;
    std::ifstream in{queue_file};
    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty())
        {
            continue;
        }
        const auto tab = line.find('\t');
        if (tab == std::string::npos)
        {
            queue.dropped.push_back(std::format("The upload queue line '{}' cannot be read, so it was dropped", line));
            continue;
        }
        QueuedUpload upload{.target = line.substr(0, tab), .file = line.substr(tab + 1)};
        std::error_code error;
        if (not targets.contains(upload.target))
        {
            queue.dropped.push_back(
                std::format("An upload of '{}' to '{}' was dropped, because that target is not set up",
                            upload.file,
                            upload.target));
        }
        else if (not std::filesystem::is_regular_file(event_folder / upload.file, error))
        {
            queue.dropped.push_back(std::format(
                "An upload of '{}' to '{}' was dropped, because the file is gone", upload.file, upload.target));
        }
        else
        {
            queue.uploads.push_back(std::move(upload));
        }
    }
    return queue;
}

void saveUploadQueue(const std::filesystem::path &queue_file, const std::vector<QueuedUpload> &uploads)
{
    std::string content;
    for (const auto &upload : uploads)
    {
        content += std::format("{}\t{}\n", upload.target, upload.file);
    }
    writeFileAtomically(queue_file, content);
}
} // namespace Pbox
