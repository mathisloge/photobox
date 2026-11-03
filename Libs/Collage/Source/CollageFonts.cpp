// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Collage/CollageFonts.hpp"
#include <format>
#include <memory>
#include <string_view>
#include <type_traits>
#include <ft2build.h>
#include <lunasvg.h>
#include FT_FREETYPE_H

namespace Pbox
{
namespace
{
struct FreeTypeLibraryDeleter
{
    void operator()(FT_Library library) const noexcept
    {
        FT_Done_FreeType(library);
    }
};

struct FreeTypeFaceDeleter
{
    void operator()(FT_Face face) const noexcept
    {
        FT_Done_Face(face);
    }
};

using FreeTypeLibrary = std::unique_ptr<std::remove_pointer_t<FT_Library>, FreeTypeLibraryDeleter>;
using FreeTypeFace = std::unique_ptr<std::remove_pointer_t<FT_Face>, FreeTypeFaceDeleter>;
} // namespace

std::expected<std::string, std::string> registerCollageFont(const std::filesystem::path &file)
{
    const auto refused = [&file](std::string_view why) {
        return std::unexpected(std::format("{}: {}", file.filename().string(), why));
    };
    FT_Library raw_library{nullptr};
    if (FT_Init_FreeType(&raw_library) != 0)
    {
        return refused("the font reader could not start");
    }
    const FreeTypeLibrary library{raw_library};
    FT_Face raw_face{nullptr};
    if (FT_New_Face(library.get(), file.c_str(), 0, &raw_face) != 0)
    {
        return refused("this is no font that can be read");
    }
    const FreeTypeFace face{raw_face};
    if (face->family_name == nullptr)
    {
        return refused("the font does not say its family name");
    }
    const bool bold = (face->style_flags & FT_STYLE_FLAG_BOLD) != 0;
    const bool italic = (face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    // plutovg guards its font table with a lock of its own, so this may overlap a render.
    if (not lunasvg_add_font_face_from_file(face->family_name, bold, italic, file.c_str()))
    {
        return refused("the renderer could not load this font");
    }
    return std::string{face->family_name};
}
} // namespace Pbox
