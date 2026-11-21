// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ProblemMaps.hpp"
#include <vector>
#include <catch2/catch_test_macros.hpp>

using Pbox::SettingsProblem;
using Pbox::Ui::takeFieldProblem;

TEST_CASE("a field's problems are taken out, and the first one is told", "[admin][problems]")
{
    std::vector<SettingsProblem> problems{
        {.file = "events", .line = std::nullopt, .field = "name", .message = "must be valid UTF-8 text"},
        {.file = "box.json", .line = std::nullopt, .field = {}, .message = "kept"},
        {.file = "events", .line = std::nullopt, .field = "name", .message = "second"},
        {.file = "events", .line = std::nullopt, .field = "names", .message = "another field"},
    };
    REQUIRE(takeFieldProblem(problems, "name") == QStringLiteral("must be valid UTF-8 text"));
    REQUIRE(problems.size() == 2);
    REQUIRE(problems.front().message == "kept");
    REQUIRE(problems.back().field == "names");
    REQUIRE(takeFieldProblem(problems, "name").isEmpty());
    REQUIRE(problems.size() == 2);
}
