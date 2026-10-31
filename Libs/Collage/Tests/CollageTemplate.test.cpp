// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdlib>
#include <string>
#include <vector>
#include <Pbox/Collage/CollageTemplate.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
const std::filesystem::path kTemplates = std::filesystem::path{PBOX_COLLAGE_TEST_DIR} / "Templates";

Pbox::CollageTemplate loaded(std::string_view name)
{
    auto collage = Pbox::CollageTemplate::load(kTemplates / name);
    REQUIRE(collage.has_value());
    return std::move(*collage);
}

bool near(Pbox::Size actual, Pbox::Size expected)
{
    return std::abs(actual.width - expected.width) <= 1 and std::abs(actual.height - expected.height) <= 1;
}
} // namespace

TEST_CASE("the print size follows the physical size at 300 dpi", "[collage][template]")
{
    REQUIRE(loaded("two-slots.svg").printSize() == Pbox::Size{1772, 1181});
}

TEST_CASE("slots are listed in document order", "[collage][template]")
{
    REQUIRE(loaded("two-slots.svg").slotIds() == std::vector<std::string>{"photo1", "photo2"});
}

TEST_CASE("slot sizes are measured at print size", "[collage][template]")
{
    const auto slots = loaded("two-slots.svg").slots(std::vector<std::string>{"photo2", "photo1"});
    REQUIRE(slots.has_value());
    REQUIRE(slots->size() == 2);
    // The order of the request is kept, because it is the order of the shots.
    REQUIRE(slots->at(0).id == "photo2");
    REQUIRE(near(slots->at(0).size, {709, 945}));
    REQUIRE(near(slots->at(1).size, {709, 945}));
}

TEST_CASE("transformed slots are measured where they are drawn", "[collage][template]")
{
    const auto slots = loaded("transformed.svg").slots(std::vector<std::string>{"photo"});
    REQUIRE(slots.has_value());
    REQUIRE(near(slots->front().size, {591, 591}));
}

TEST_CASE("a missing slot is named", "[collage][template]")
{
    const auto slots = loaded("two-slots.svg").slots(std::vector<std::string>{"photo1", "photo9"});
    REQUIRE_FALSE(slots.has_value());
    REQUIRE(slots.error() == "the template has no photo slot 'photo9'");
}

TEST_CASE("broken templates are reported", "[collage][template]")
{
    REQUIRE(Pbox::CollageTemplate::load(kTemplates / "missing.svg").error() == "the template file cannot be read");
    REQUIRE(Pbox::CollageTemplate::fromSvg("<svg").error() == "the template is not a valid SVG");
    REQUIRE(Pbox::CollageTemplate::fromSvg(R"(<svg xmlns="http://www.w3.org/2000/svg"></svg>)").error() ==
            "the template has no size");
}

TEST_CASE("huge templates are capped", "[collage][template]")
{
    const auto collage = Pbox::CollageTemplate::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="2000mm" height="1000mm" viewBox="0 0 2000 1000"/>)");
    REQUIRE(collage.has_value());
    REQUIRE(collage->printSize().width == 4000);
    REQUIRE(collage->printSize().height == 2000);
}
