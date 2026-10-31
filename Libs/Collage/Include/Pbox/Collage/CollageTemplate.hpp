// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <expected>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <Pbox/Imaging/Image.hpp>

namespace Pbox
{
/// A collage that cannot be rendered, for example because a slot is missing.
class CollageError : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

/// A place in the template that one photo fills.
struct CollageSlot
{
    /// The id of the slot's <image> element.
    std::string id;
    /// The slot's size in pixels at print size.
    Size size;
    bool operator==(const CollageSlot &) const = default;
};

/**
 * An Inkscape SVG with photo slots, measured once when it is loaded.
 *
 * A slot is an <image> element with an id. The collage prints at the
 * template's physical size at 300 dpi, so a 15 × 10 cm template becomes
 * 1772 × 1181 pixels.
 */
class CollageTemplate
{
  public:
    /**
     * Reads and measures a template file.
     *
     * @returns a message for the admin when the file cannot be read, is not an
     * SVG, has no size or has a photo slot without a size.
     */
    static std::expected<CollageTemplate, std::string> load(const std::filesystem::path &file);
    /// Measures a template that is already in memory. Fails like load().
    static std::expected<CollageTemplate, std::string> fromSvg(std::string svg);

    /// Capped at 4000 pixels on the longer side, so a mistaken template cannot exhaust memory.
    Size printSize() const noexcept;
    /// Every slot in document order, for the admin to choose from.
    std::vector<std::string> slotIds() const;
    /// The slots for these ids in the same order, or the first id the template does not have.
    std::expected<std::vector<CollageSlot>, std::string> slots(std::span<const std::string> ids) const;
    /// The template text. Every render parses its own copy, so templates can be rendered on any thread.
    const std::string &svg() const noexcept;

  private:
    CollageTemplate(std::string svg, Size print_size, std::vector<CollageSlot> slots);

    std::string svg_;
    Size print_size_;
    std::vector<CollageSlot> slots_;
};
} // namespace Pbox
