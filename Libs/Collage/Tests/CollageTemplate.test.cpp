// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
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
    const auto missing = Pbox::CollageTemplate::load(kTemplates / "missing.svg");
    REQUIRE_FALSE(missing.has_value());
    REQUIRE(missing.error() == "the template file cannot be read");
    const auto folder = Pbox::CollageTemplate::load(kTemplates);
    REQUIRE_FALSE(folder.has_value());
    REQUIRE(folder.error() == "the template file cannot be read");
    const auto broken = Pbox::CollageTemplate::fromSvg("<svg");
    REQUIRE_FALSE(broken.has_value());
    REQUIRE(broken.error() == "the template is not a valid SVG");
    const auto sizeless = Pbox::CollageTemplate::fromSvg(R"(<svg xmlns="http://www.w3.org/2000/svg"></svg>)");
    REQUIRE_FALSE(sizeless.has_value());
    REQUIRE(sizeless.error() == "the template has no size");
}

TEST_CASE("an image without a size is not a slot", "[collage][template]")
{
    const auto collage = Pbox::CollageTemplate::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="100mm" height="50mm" viewBox="0 0 100 50">)"
        R"(<image id="first" x="0" y="0" width="20" height="20"/>)"
        R"(<image id="empty" x="10" y="10" width="0" height="20"/>)"
        R"(<image id="second" x="30" y="0" width="20" height="20"/></svg>)");
    REQUIRE(collage.has_value());
    REQUIRE(collage->slotIds() == std::vector<std::string>{"first", "second"});
    const std::vector<std::string> empty{"empty"};
    REQUIRE_FALSE(collage->slots(empty).has_value());
}

TEST_CASE("an image without a size may link to a file", "[collage][template]")
{
    const auto collage = Pbox::CollageTemplate::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="100mm" height="50mm" viewBox="0 0 100 50">)"
        R"(<image id="first" x="0" y="0" width="20" height="20"/>)"
        R"(<image id="empty" href="missing.png" x="10" y="10" width="0" height="20"/></svg>)");
    REQUIRE(collage.has_value());
    const std::vector<std::string> first{"first"};
    REQUIRE(collage->slots(first).has_value());
}

TEST_CASE("a template too small for a pixel has no size", "[collage][template]")
{
    const auto collage =
        Pbox::CollageTemplate::fromSvg(R"(<svg xmlns="http://www.w3.org/2000/svg" width="0.01" height="50"></svg>)");
    REQUIRE_FALSE(collage.has_value());
    REQUIRE(collage.error() == "the template has no size");
}

TEST_CASE("huge templates are capped", "[collage][template]")
{
    const auto collage = Pbox::CollageTemplate::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="2000mm" height="1000mm" viewBox="0 0 2000 1000"/>)");
    REQUIRE(collage.has_value());
    REQUIRE(collage->printSize().width == 4000);
    REQUIRE(collage->printSize().height == 2000);
}

TEST_CASE("linked images that are not filled with photos are reported", "[collage][template]")
{
    // Linked files would be looked up next to the running box, not next to the
    // template, and silently vanish from every print.
    const auto collage = Pbox::CollageTemplate::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="100mm" height="50mm" viewBox="0 0 100 50">)"
        R"(<image id="photo1" x="0" y="0" width="40" height="40" xlink:href="placeholder.jpg"/>)"
        R"(<image id="logo" x="50" y="0" width="20" height="20" xlink:href="logo.png"/>)"
        R"(<image x="80" y="0" width="10" height="10" href="star.png"/></svg>)");
    REQUIRE(collage.has_value());

    const auto only_photo = collage->slots(std::vector<std::string>{"photo1"});
    REQUIRE_FALSE(only_photo.has_value());
    REQUIRE(only_photo.error() == "the image 'logo' is linked to a file, embed it in Inkscape so it appears in prints");

    // A linked image that is filled with a photo does no harm, but the one without an id still does.
    const auto with_logo = collage->slots(std::vector<std::string>{"photo1", "logo"});
    REQUIRE_FALSE(with_logo.has_value());
    REQUIRE(with_logo.error() ==
            "an image without an id is linked to a file, embed it in Inkscape so it appears in prints");
}

TEST_CASE("embedded images are fine", "[collage][template]")
{
    const auto collage = Pbox::CollageTemplate::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="100mm" height="50mm" viewBox="0 0 100 50">)"
        R"(<image id="photo1" x="0" y="0" width="40" height="40"/>)"
        R"(<image id="logo" x="50" y="0" width="20" height="20" href="data:image/png;base64,AAAA"/></svg>)");
    REQUIRE(collage.has_value());
    REQUIRE(collage->slots(std::vector<std::string>{"photo1"}).has_value());
}
