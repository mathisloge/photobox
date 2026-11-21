// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WarningText.hpp"
#include <QCoreApplication>
#include <QLocale>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <variant>

namespace Pbox::Ui
{
namespace
{
QString formatted(const WarningValue &value)
{
    // The guests read German, so the system's locale must not change the decimal comma.
    const QLocale german{QLocale::German};
    return std::visit(
        [&german](const auto &item) {
            using Item = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<Item, std::string>)
            {
                return QString::fromStdString(item);
            }
            else if constexpr (std::is_same_v<Item, std::int64_t>)
            {
                return german.toString(static_cast<qlonglong>(item));
            }
            else
            {
                return german.toString(item, 'f', 1);
            }
        },
        value);
}
} // namespace

QString warningText(const GuestWarning &warning)
{
    return warningText(warning.text);
}

QString warningText(const WarningText &text)
{
    const int count = text.count.has_value() ? static_cast<int>(*text.count) : -1;
    const QString source = QCoreApplication::translate(text.context.c_str(), text.source.c_str(), nullptr, count);

    QString result;
    result.reserve(source.size());
    for (qsizetype i = 0; i < source.size(); ++i)
    {
        const QChar current = source.at(i);
        if (current == u'%' and i + 1 < source.size())
        {
            const auto digit = source.at(i + 1).unicode();
            const std::size_t index = digit - u'1';
            if (digit >= u'1' and digit <= u'9' and index < text.values.size())
            {
                result += formatted(text.values[index]);
                ++i;
                continue;
            }
        }
        result += current;
    }
    return result;
}
} // namespace Pbox::Ui
