// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>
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
} // namespace Pbox::Ui
