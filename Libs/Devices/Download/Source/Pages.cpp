// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pages.hpp"
#include <algorithm>
#include <format>
#include <fstream>
#include <string>
#include <utility>
#include <Pbox/Logging/Logger.hpp>
#include <fcntl.h>
#include <unistd.h>

DEFINE_LOGGER(download);

namespace Pbox::Download
{
namespace
{
constexpr std::string_view kPagesFile = "downloads.txt";

std::string escapeHtml(std::string_view text)
{
    std::string escaped;
    escaped.reserve(text.size());
    for (const char c : text)
    {
        switch (c)
        {
        case '&':
            escaped += "&amp;";
            break;
        case '<':
            escaped += "&lt;";
            break;
        case '>':
            escaped += "&gt;";
            break;
        case '"':
            escaped += "&quot;";
            break;
        case '\'':
            escaped += "&#39;";
            break;
        default:
            escaped += c;
        }
    }
    return escaped;
}

// Plain and small, with nothing loaded from elsewhere, because the box's network may have no internet.
constexpr std::string_view kStyle =
    "body{margin:0;padding:16px;font-family:sans-serif;background:#f6f1e7;color:#222}"
    "h1{font-size:1.4em;margin:0 0 16px}p{font-size:1.1em}"
    "figure{margin:0 0 24px}img{display:block;width:100%;height:auto;border-radius:4px}"
    "a.save{display:block;margin-top:8px;padding:14px;text-align:center;background:#222;color:#fff;"
    "border-radius:6px;text-decoration:none;font-size:1.1em}";

std::string document(std::string_view title, std::string_view body)
{
    return std::format("<!doctype html>\n<html><head><meta charset=\"utf-8\">"
                       "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
                       "<title>{}</title><style>{}</style></head>\n<body>{}</body></html>\n",
                       escapeHtml(title),
                       kStyle,
                       body);
}
} // namespace

bool isPageId(std::string_view id)
{
    return id.size() == 32 and
           std::ranges::all_of(id, [](char c) { return (c >= '0' and c <= '9') or (c >= 'a' and c <= 'f'); });
}

bool isSafePhoto(std::string_view file)
{
    constexpr std::string_view kFolder = "photos/";
    constexpr std::string_view kExtension = ".jpg";
    if (not file.starts_with(kFolder) or not file.ends_with(kExtension))
    {
        return false;
    }
    const auto name = file.substr(kFolder.size(), file.size() - kFolder.size() - kExtension.size());
    return not name.empty() and std::ranges::all_of(name, [](char c) {
        return (c >= 'a' and c <= 'z') or (c >= 'A' and c <= 'Z') or (c >= '0' and c <= '9') or c == '-' or c == '_';
    });
}

Pages::Pages(const std::filesystem::path &event_folder)
    : file_{event_folder / kPagesFile}
{
    std::ifstream in{file_};
    std::error_code missing;
    // Without the file every earlier link is gone, so a file that is there but unreadable must be noticed.
    if (not in and std::filesystem::exists(file_, missing))
    {
        LOG_ERROR(logger_download(), "{} could not be read, so earlier download links do not work", file_.string());
    }
    std::string line;
    std::size_t skipped{0};
    while (std::getline(in, line))
    {
        needs_line_break_ = in.eof();
        const auto tab = line.find('\t');
        if (tab == std::string::npos or not isPageId(std::string_view{line}.substr(0, tab)) or
            not isSafePhoto(std::string_view{line}.substr(tab + 1)))
        {
            ++skipped;
            continue;
        }
        pages_[line.substr(0, tab)].push_back(line.substr(tab + 1));
    }
    if (in.bad())
    {
        LOG_ERROR(
            logger_download(), "{} could only be read in part, so some download links do not work", file_.string());
    }
    if (skipped > 0)
    {
        LOG_WARNING(logger_download(), "{} lines of {} could not be read and were skipped", skipped, file_.string());
    }
}

bool Pages::add(const std::string &id, std::string file)
{
    if (not isPageId(id) or not isSafePhoto(file))
    {
        return false;
    }
    append(std::format("{}\t{}\n", id, file));
    pages_[id].push_back(std::move(file));
    return true;
}

void Pages::append(const std::string &line)
{
    const auto text = needs_line_break_ ? "\n" + line : line;
    // Synced, because the photo itself is synced and its link must survive a power cut as well.
    const int fd = ::open(file_.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
    const bool written =
        fd >= 0 and ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size()) and ::fsync(fd) == 0;
    if (fd >= 0)
    {
        ::close(fd);
    }
    // A failed write may have left a cut line behind, so the next one starts on its own again.
    needs_line_break_ = not written;
    if (not written)
    {
        LOG_WARNING(logger_download(),
                    "{} could not be written, so a photo is only shared until the next start",
                    file_.string());
    }
}

std::optional<std::vector<PagePhoto>> Pages::photos(const std::string &id) const
{
    const auto page = pages_.find(id);
    if (page == pages_.end())
    {
        return std::nullopt;
    }
    const auto &files = page->second;
    // The newest is the result, such as the collage, so it comes first and the rest keep their order.
    std::vector<PagePhoto> ordered{{.number = files.size(), .file = files.back()}};
    for (std::size_t i = 0; i + 1 < files.size(); ++i)
    {
        ordered.push_back({.number = i + 1, .file = files[i]});
    }
    return ordered;
}

std::optional<std::string> Pages::photo(const std::string &id, std::size_t number) const
{
    const auto page = pages_.find(id);
    if (page == pages_.end() or number == 0 or number > page->second.size())
    {
        return std::nullopt;
    }
    return page->second[number - 1];
}

std::string pageHtml(const std::string &id, std::span<const PagePhoto> photos, const DownloadTexts &texts)
{
    std::string body = std::format("<h1>{}</h1>\n", escapeHtml(texts.title));
    for (const auto &photo : photos)
    {
        const auto name = std::filesystem::path{photo.file}.filename().string();
        body += std::format("<figure><img src=\"/d/{0}/{1}.jpg\" loading=\"lazy\" alt=\"\">"
                            "<a class=\"save\" href=\"/d/{0}/{1}.jpg?save\" download=\"{2}\">{3}</a></figure>\n",
                            escapeHtml(id),
                            photo.number,
                            escapeHtml(name),
                            escapeHtml(texts.save));
    }
    return document(texts.title, body);
}

std::string notFoundHtml(const DownloadTexts &texts)
{
    return document(texts.title, std::format("<p>{}</p>\n", escapeHtml(texts.not_found)));
}
} // namespace Pbox::Download
