// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EventId.hpp"
#include <cstdint>
#include <format>
#include <memory>
#include <utility>
#include <unicode/translit.h>
#include <unicode/unistr.h>

namespace Pbox
{
namespace
{
// ICU spells out every script in Latin letters. The German rules come first,
// so "ü" becomes "ue" instead of a plain "u".
std::string transliterated(std::string_view name)
{
    UErrorCode status{U_ZERO_ERROR};
    const std::unique_ptr<icu::Transliterator> transliterator{
        icu::Transliterator::createInstance("de-ASCII; Any-Latin; Latin-ASCII; Lower", UTRANS_FORWARD, status)};
    if (U_FAILURE(status) or transliterator == nullptr)
    {
        // Without ICU's data the name keeps only its ASCII letters, which is still a safe id.
        return std::string{name};
    }
    auto text = icu::UnicodeString::fromUTF8(icu::StringPiece{name.data(), static_cast<std::int32_t>(name.size())});
    transliterator->transliterate(text);
    std::string result;
    text.toUTF8String(result);
    return result;
}

// Keeps ASCII letters and digits, and turns every other run of characters into one dash.
std::string slug(std::string_view name)
{
    std::string result;
    bool pending_dash{false};
    for (const char c : name)
    {
        const bool digit = c >= '0' and c <= '9';
        const bool lower = c >= 'a' and c <= 'z';
        const bool upper = c >= 'A' and c <= 'Z';
        if (not digit and not lower and not upper)
        {
            pending_dash = true;
            continue;
        }
        if (std::exchange(pending_dash, false) and not result.empty())
        {
            result += '-';
        }
        result += upper ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return result;
}
} // namespace

std::string eventIdFor(std::string_view name,
                       std::optional<std::chrono::year_month_day> date,
                       const std::function<bool(std::string_view)> &taken)
{
    auto base = slug(transliterated(name));
    // Folder names are limited to 255 bytes, and a long name in another script grows when spelled out.
    constexpr std::size_t kMaxSlug = 64;
    if (base.size() > kMaxSlug)
    {
        base.resize(kMaxSlug);
        while (not base.empty() and base.back() == '-')
        {
            base.pop_back();
        }
    }
    if (base.empty())
    {
        base = "event";
    }
    if (date.has_value())
    {
        base = std::format("{:%F}-{}", *date, base);
    }
    if (not taken(base))
    {
        return base;
    }
    for (int number = 2;; ++number)
    {
        auto candidate = std::format("{}-{}", base, number);
        if (not taken(candidate))
        {
            return candidate;
        }
    }
}

bool isEventId(std::string_view id)
{
    // 255 bytes is the longest folder name file systems accept.
    return not id.empty() and id.size() <= 255 and id != "." and id != ".." and not id.contains('/') and
           not id.contains('\0');
}
} // namespace Pbox
