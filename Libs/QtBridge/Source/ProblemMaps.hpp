// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <algorithm>
#include <string_view>
#include <vector>
#include <Pbox/Settings/SettingsProblem.hpp>

namespace Pbox::Ui
{
/// Problems as the pages read them: a list of maps, and each field's first message.
struct ProblemMaps
{
    /// Each a map of file, line (0 when unknown), field and message.
    QVariantList shown;
    /// The first message for each field. A problem without a field is only in the list.
    QVariantMap by_field;
};

/// Builds what the menu and the sections hand to QML, so both name a problem's parts the same way.
inline ProblemMaps problemMaps(const std::vector<SettingsProblem> &problems)
{
    ProblemMaps maps;
    for (const auto &problem : problems)
    {
        const auto field = QString::fromStdString(problem.field);
        const auto message = QString::fromStdString(problem.message);
        maps.shown.append(QVariantMap{{QStringLiteral("file"), QString::fromStdString(problem.file.generic_string())},
                                      {QStringLiteral("line"), problem.line.value_or(0)},
                                      {QStringLiteral("field"), field},
                                      {QStringLiteral("message"), message}});
        if (not field.isEmpty() and not maps.by_field.contains(field))
        {
            maps.by_field.insert(field, message);
        }
    }
    return maps;
}

/// Takes every problem of one field out of the list, so it can show at another field. Says the first one's message.
inline QString takeFieldProblem(std::vector<SettingsProblem> &problems, std::string_view field)
{
    const auto of_field = [field](const SettingsProblem &problem) { return problem.field == field; };
    QString message;
    if (const auto first = std::ranges::find_if(problems, of_field); first != problems.end())
    {
        message = QString::fromStdString(first->message);
    }
    std::erase_if(problems, of_field);
    return message;
}
} // namespace Pbox::Ui
