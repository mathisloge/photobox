// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "StorageTargets.hpp"
#include <vector>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("a storage target that names no kind is left out and shown", "[box][status]")
{
    std::vector<Pbox::DeviceStatus> left_out;
    const auto targets = Pbox::makeStorageTargets({{.id = "cloud"}}, left_out);
    REQUIRE(targets.empty());
    REQUIRE(left_out.size() == 1);
    REQUIRE(left_out.front().name == "cloud");
    REQUIRE(left_out.front().kind == Pbox::DeviceKind::StorageTarget);
    REQUIRE(left_out.front().health == Pbox::DeviceHealth::Error);
    REQUIRE(left_out.front().detail == "names no kind of storage");
}
