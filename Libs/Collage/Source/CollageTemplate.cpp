// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Collage/CollageTemplate.hpp"
#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <lunasvg.h>

namespace Pbox
{
namespace
{
// lunasvg measures in CSS pixels, which are 96 per inch. Prints use 300.
constexpr double kPrintScale = 300.0 / 96.0;
constexpr double kLongestSide = 4000.0;

int rounded(double value)
{
    return static_cast<int>(std::lround(value));
}
} // namespace

CollageTemplate::CollageTemplate(std::string svg, Size print_size, std::vector<CollageSlot> slots)
    : svg_{std::move(svg)}
    , print_size_{print_size}
    , slots_{std::move(slots)}
{}

std::expected<CollageTemplate, std::string> CollageTemplate::load(const std::filesystem::path &file)
{
    std::ifstream stream{file, std::ios::binary};
    if (not stream)
    {
        return std::unexpected(std::string{"the template file cannot be read"});
    }
    try
    {
        return fromSvg(std::string{std::istreambuf_iterator<char>{stream}, {}});
    }
    catch (const std::ios_base::failure &)
    {
        return std::unexpected(std::string{"the template file cannot be read"});
    }
}

std::expected<CollageTemplate, std::string> CollageTemplate::fromSvg(std::string svg)
{
    const auto document = lunasvg::Document::loadFromData(svg);
    if (document == nullptr)
    {
        return std::unexpected(std::string{"the template is not a valid SVG"});
    }
    const double width = document->width();
    const double height = document->height();
    if (not(width > 0.0) or not(height > 0.0))
    {
        return std::unexpected(std::string{"the template has no size"});
    }
    const double scale = std::min(kPrintScale, kLongestSide / std::max(width, height));
    const Size print_size{rounded(width * scale), rounded(height * scale)};

    std::vector<CollageSlot> slots;
    for (const auto &element : document->querySelectorAll("image[id]"))
    {
        const auto box = element.getGlobalBoundingBox();
        slots.push_back({.id = element.getAttribute("id"), .size = {rounded(box.w * scale), rounded(box.h * scale)}});
    }
    return CollageTemplate{std::move(svg), print_size, std::move(slots)};
}

Size CollageTemplate::printSize() const noexcept
{
    return print_size_;
}

std::vector<std::string> CollageTemplate::slotIds() const
{
    std::vector<std::string> ids;
    ids.reserve(slots_.size());
    std::ranges::transform(slots_, std::back_inserter(ids), &CollageSlot::id);
    return ids;
}

std::expected<std::vector<CollageSlot>, std::string> CollageTemplate::slots(std::span<const std::string> ids) const
{
    std::vector<CollageSlot> result;
    result.reserve(ids.size());
    for (const auto &id : ids)
    {
        const auto it = std::ranges::find(slots_, id, &CollageSlot::id);
        if (it == slots_.end())
        {
            return std::unexpected(std::format("the template has no photo slot '{}'", id));
        }
        result.push_back(*it);
    }
    return result;
}

const std::string &CollageTemplate::svg() const noexcept
{
    return svg_;
}
} // namespace Pbox
