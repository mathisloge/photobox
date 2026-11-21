// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <functional>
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
    WarningImportance importance{WarningImportance::Problem};
    WarningText text;
    bool operator==(const GuestWarning &) const = default;
};

/// Gets the source's whole current set. Called on any thread.
using WarningObserver = std::move_only_function<void(std::vector<GuestWarning>)>;

/// A device that may ask guests to tell the staff about something.
class WarningSource
{
  public:
    /**
     * Called once right away with the current set, then on every change, from any thread.
     *
     * An empty observer stops the calls. Once this returns, the old observer is not called again. The default has
     * nothing to tell.
     */
    virtual void setWarningObserver(WarningObserver observer)
    {
        if (observer)
        {
            observer({});
        }
    }

  protected:
    ~WarningSource() = default;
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
