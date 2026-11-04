// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Box/EventFonts.hpp"
#include <algorithm>
#include <system_error>
#include <utility>
#include <vector>
#include <Pbox/Collage/CollageFonts.hpp>
#include <Pbox/Logging/Logger.hpp>

DEFINE_LOGGER(box);

namespace Pbox
{
EventFonts::EventFonts()
    : EventFonts{registerCollageFont}
{}

EventFonts::EventFonts(Register register_font)
    : register_font_{std::move(register_font)}
{}

void EventFonts::load(const std::filesystem::path &event_folder)
{
    // A folder that cannot be listed is the same as an empty one, because a font must never hold up the box.
    std::error_code error;
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator file{event_folder / "fonts", error}, end; not error and file != end;
         file.increment(error))
    {
        files.push_back(file->path());
    }
    // Which file wins when two bring the same family must not depend on the folder's order.
    std::ranges::sort(files);
    for (const auto &file : files)
    {
        if (not known_.insert(file).second)
        {
            continue;
        }
        if (const auto family = register_font_(file); family)
        {
            LOG_INFO(logger_box(), "Collages know the font '{}'", *family);
        }
        else
        {
            LOG_WARNING(logger_box(), "A font was left out: {}", family.error());
        }
    }
}

std::expected<std::string, std::string> EventFonts::add(const std::filesystem::path &file)
{
    auto family = register_font_(file);
    if (family)
    {
        known_.insert(file);
    }
    return family;
}
} // namespace Pbox
