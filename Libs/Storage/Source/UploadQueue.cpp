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
                            const std::set<std::string> &targets,
                            const std::set<std::string> &forget)
{
    LoadedQueue queue;
    std::error_code error;
    if (not std::filesystem::exists(queue_file, error))
    {
        // Only a file that is really missing is an empty queue.
        queue.readable = not error;
        return queue;
    }
    std::ifstream in{queue_file};
    if (not in or std::filesystem::is_directory(queue_file, error))
    {
        queue.readable = false;
        queue.notes.push_back(
            std::format("The upload queue {} cannot be read, so it is left as it is", queue_file.string()));
        return queue;
    }
    return readUploadQueue(in, event_folder, targets, forget);
}

bool photoIsGone(const std::filesystem::path &file)
{
    std::error_code error;
    if (std::filesystem::is_regular_file(file, error))
    {
        return false;
    }
    return not error or error == std::errc::no_such_file_or_directory or error == std::errc::not_a_directory;
}

LoadedQueue readUploadQueue(std::istream &in,
                            const std::filesystem::path &event_folder,
                            const std::set<std::string> &targets,
                            const std::set<std::string> &forget)
{
    LoadedQueue queue;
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
            queue.notes.push_back(std::format("The upload queue line '{}' cannot be read, so it was dropped", line));
            continue;
        }
        QueuedUpload upload{.target = line.substr(0, tab), .file = line.substr(tab + 1)};
        if (forget.contains(upload.target))
        {
            ++queue.forgotten;
            continue;
        }
        if (photoIsGone(event_folder / upload.file))
        {
            queue.notes.push_back(std::format(
                "An upload of '{}' to '{}' was dropped, because the file is gone", upload.file, upload.target));
            continue;
        }
        if (not targets.contains(upload.target))
        {
            queue.notes.push_back(std::format(
                "An upload of '{}' to '{}' waits until that target is set up again", upload.file, upload.target));
        }
        queue.uploads.push_back(std::move(upload));
    }
    if (in.bad())
    {
        queue.readable = false;
        queue.notes.emplace_back("The upload queue could not be read to its end, so it is left as it is");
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
