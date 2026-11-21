// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace Pbox
{
/// How urgently the staff should hear of a warning. Guests see the most important ones first.
enum class WarningImportance : std::uint8_t
{
    /// Something the staff should look at soon, such as storage that runs low.
    Notice,
    /// Something that stops a part of the box, such as a printer without paper.
    Problem,
    /// Something that loses photos, such as saves that fail.
    Critical,
};

/// A value the text fills in for %1, %2 and so on, in order.
using WarningValue = std::variant<std::string, std::int64_t, double>;

/**
 * A text guests read, still untranslated.
 *
 * The core never reads it. The guest screen translates it in its context and fills in the values.
 */
struct WarningText
{
    /// The translation context, such as "CupsPrinter".
    std::string context;
    /// The German source text.
    std::string source;
    /// The values for %1, %2 and so on. Numbers show in German format.
    std::vector<WarningValue> values{};
    /// The count for plural forms (%n), when the text has them.
    std::optional<std::int64_t> count{};
    bool operator==(const WarningText &) const = default;
};

/// Asks guests to tell the staff about something a device noticed. It never stops a session.
struct GuestWarning
{
    /// Stable and unique, such as "cups.no-paper".
    std::string id;
    /// Decides the order guests see the warnings in.
    WarningImportance importance{WarningImportance::Problem};
    /// What guests read, in the German source language.
    WarningText text;
    /// What the staff can do about it, shown on the admin's status page. Optional.
    std::optional<WarningText> staff_hint{};
    bool operator==(const GuestWarning &) const = default;
};
} // namespace Pbox

/**
 * Marks a text for lupdate, which reads it like QT_TRANSLATE_NOOP, and makes the WarningText.
 *
 * Both arguments must be string literals, because lupdate silently skips a constexpr name. The parameters are not
 * called context and source, because the preprocessor would replace the designators too.
 */
#define PBOX_WARNING_TEXT(translation_context, source_text)                                                            \
    (::Pbox::WarningText{.context = (translation_context), .source = (source_text)})
