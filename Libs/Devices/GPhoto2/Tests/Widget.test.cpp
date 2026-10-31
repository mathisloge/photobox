// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Widget.hpp"
#include <memory>
#include <stdexcept>
#include <catch2/catch_test_macros.hpp>
#include <gphoto2/gphoto2-widget.h>

using Pbox::GPhoto2::Detail::assignValue;
using Pbox::GPhoto2::Detail::toWidget;

namespace
{
struct WidgetDeleter
{
    void operator()(CameraWidget *widget) const noexcept
    {
        gp_widget_free(widget);
    }
};
using WidgetPtr = std::unique_ptr<CameraWidget, WidgetDeleter>;

WidgetPtr makeWidget(CameraWidgetType type, const char *name, const char *label)
{
    CameraWidget *widget{nullptr};
    REQUIRE(gp_widget_new(type, label, &widget) == GP_OK);
    REQUIRE(gp_widget_set_name(widget, name) == GP_OK);
    return WidgetPtr{widget};
}

WidgetPtr makeIso(const char *value)
{
    auto widget = makeWidget(GP_WIDGET_RADIO, "iso", "ISO Speed");
    for (const char *choice : {"Auto", "100", "200"})
    {
        gp_widget_add_choice(widget.get(), choice);
    }
    gp_widget_set_value(widget.get(), value);
    return widget;
}
} // namespace

TEST_CASE("radio widgets become choices", "[gphoto2]")
{
    const auto widget = toWidget(makeIso("100").get());
    REQUIRE(widget.name == "iso");
    REQUIRE(widget.label == "ISO Speed");
    REQUIRE(widget.kind == Pbox::SettingKind::Choice);
    REQUIRE(widget.value == "100");
    REQUIRE(widget.choices == std::vector<std::string>{"Auto", "100", "200"});
    REQUIRE_FALSE(widget.read_only);
}

TEST_CASE("a value outside the choices is still listed", "[gphoto2]")
{
    REQUIRE(toWidget(makeIso("6400").get()).value == "6400");
}

TEST_CASE("toggles read as 0 or 1", "[gphoto2]")
{
    auto toggle = makeWidget(GP_WIDGET_TOGGLE, "autofocusdrive", "Drive Canon DSLR Autofocus");
    int on{1};
    gp_widget_set_value(toggle.get(), &on);
    const auto widget = toWidget(toggle.get());
    REQUIRE(widget.kind == Pbox::SettingKind::Toggle);
    REQUIRE(widget.value == "1");
}

TEST_CASE("ranges format their value", "[gphoto2]")
{
    auto range = makeWidget(GP_WIDGET_RANGE, "exposurecompensation", "Exposure Compensation");
    gp_widget_set_range(range.get(), -2.0F, 2.0F, 0.5F);
    float value{0.5F};
    gp_widget_set_value(range.get(), &value);
    const auto widget = toWidget(range.get());
    REQUIRE(widget.kind == Pbox::SettingKind::Range);
    REQUIRE(widget.value == "0.5");
}

TEST_CASE("read-only widgets are marked", "[gphoto2]")
{
    auto widget = makeIso("100");
    gp_widget_set_readonly(widget.get(), 1);
    REQUIRE(toWidget(widget.get()).read_only);
}

TEST_CASE("buttons become actions", "[gphoto2]")
{
    auto button = makeWidget(GP_WIDGET_BUTTON, "autofocus", "Autofocus");
    REQUIRE(toWidget(button.get()).kind == Pbox::SettingKind::Action);
}

TEST_CASE("assigning a choice writes it", "[gphoto2]")
{
    auto widget = makeIso("Auto");
    assignValue(widget.get(), "200");
    REQUIRE(toWidget(widget.get()).value == "200");
}

TEST_CASE("assigning a value outside the choices is rejected", "[gphoto2]")
{
    auto widget = makeIso("Auto");
    REQUIRE_THROWS_AS(assignValue(widget.get(), "6400"), std::invalid_argument);
    REQUIRE(toWidget(widget.get()).value == "Auto");
}

TEST_CASE("assigning a range value outside its bounds is rejected", "[gphoto2]")
{
    auto range = makeWidget(GP_WIDGET_RANGE, "exposurecompensation", "Exposure Compensation");
    gp_widget_set_range(range.get(), -2.0F, 2.0F, 0.5F);
    REQUIRE_THROWS_AS(assignValue(range.get(), "3"), std::invalid_argument);
    REQUIRE_THROWS_AS(assignValue(range.get(), "abc"), std::invalid_argument);
    assignValue(range.get(), "-1.5");
    REQUIRE(toWidget(range.get()).value == "-1.5");
}

TEST_CASE("assigning a toggle accepts only 0 and 1", "[gphoto2]")
{
    auto toggle = makeWidget(GP_WIDGET_TOGGLE, "autofocusdrive", "Autofocus");
    assignValue(toggle.get(), "1");
    REQUIRE(toWidget(toggle.get()).value == "1");
    REQUIRE_THROWS_AS(assignValue(toggle.get(), "yes"), std::invalid_argument);
}

TEST_CASE("assigning a read-only widget is rejected", "[gphoto2]")
{
    auto widget = makeIso("Auto");
    gp_widget_set_readonly(widget.get(), 1);
    REQUIRE_THROWS_AS(assignValue(widget.get(), "100"), std::invalid_argument);
}
