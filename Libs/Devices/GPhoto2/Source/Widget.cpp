// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Widget.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <stdexcept>
#include <string>
#include <gphoto2/gphoto2-result.h>

namespace Pbox::GPhoto2::Detail
{
namespace
{
void check(int result, std::string_view what)
{
    if (result < GP_OK)
    {
        throw Error{what, result};
    }
}

std::string text(const char *value)
{
    return value == nullptr ? std::string{} : std::string{value};
}

std::vector<std::string> choicesOf(CameraWidget *widget)
{
    std::vector<std::string> choices;
    const int count = gp_widget_count_choices(widget);
    for (int i = 0; i < count; ++i)
    {
        const char *choice{nullptr};
        check(gp_widget_get_choice(widget, i, &choice), "Could not read a setting choice");
        choices.push_back(text(choice));
    }
    return choices;
}

CameraWidgetType typeOf(CameraWidget *widget)
{
    CameraWidgetType type{};
    check(gp_widget_get_type(widget, &type), "Could not read a setting type");
    return type;
}
} // namespace

Widget toWidget(CameraWidget *widget)
{
    Widget result;
    const char *name{nullptr};
    const char *label{nullptr};
    int read_only{0};
    check(gp_widget_get_name(widget, &name), "Could not read a setting name");
    check(gp_widget_get_label(widget, &label), "Could not read a setting label");
    check(gp_widget_get_readonly(widget, &read_only), "Could not read whether a setting is read-only");
    result.name = text(name);
    result.label = text(label);
    result.read_only = read_only != 0;

    switch (typeOf(widget))
    {
    case GP_WIDGET_RADIO:
    case GP_WIDGET_MENU: {
        const char *value{nullptr};
        check(gp_widget_get_value(widget, &value), "Could not read a setting value");
        result.kind = SettingKind::Choice;
        // Cameras sometimes report a value that is not one of their choices,
        // for example the aperture in a fully automatic mode. It is shown as is.
        result.value = text(value);
        result.choices = choicesOf(widget);
        break;
    }
    case GP_WIDGET_TOGGLE: {
        int value{0};
        check(gp_widget_get_value(widget, &value), "Could not read a setting value");
        result.kind = SettingKind::Toggle;
        result.value = value != 0 ? "1" : "0";
        break;
    }
    case GP_WIDGET_RANGE: {
        float value{0};
        check(gp_widget_get_value(widget, &value), "Could not read a setting value");
        result.kind = SettingKind::Range;
        result.value = std::format("{}", value);
        break;
    }
    case GP_WIDGET_TEXT: {
        const char *value{nullptr};
        check(gp_widget_get_value(widget, &value), "Could not read a setting value");
        result.kind = SettingKind::Text;
        result.value = text(value);
        break;
    }
    case GP_WIDGET_DATE: {
        int value{0};
        check(gp_widget_get_value(widget, &value), "Could not read a setting value");
        result.kind = SettingKind::Text;
        result.value = std::to_string(value);
        // Dates are shown but cannot be changed through a value.
        result.read_only = true;
        break;
    }
    case GP_WIDGET_BUTTON:
        result.kind = SettingKind::Action;
        break;
    case GP_WIDGET_WINDOW:
    case GP_WIDGET_SECTION:
        throw Error{"A settings section is not a setting", GP_ERROR_BAD_PARAMETERS};
    }
    return result;
}

void assignValue(CameraWidget *widget, std::string_view value)
{
    int read_only{0};
    check(gp_widget_get_readonly(widget, &read_only), "Could not read whether a setting is read-only");
    if (read_only != 0)
    {
        throw std::invalid_argument{"The setting is read-only"};
    }
    const std::string owned{value};
    switch (typeOf(widget))
    {
    case GP_WIDGET_RADIO:
    case GP_WIDGET_MENU: {
        const auto choices = choicesOf(widget);
        if (std::ranges::find(choices, owned) == choices.end())
        {
            throw std::invalid_argument{std::format("'{}' is not one of the setting's choices", owned)};
        }
        check(gp_widget_set_value(widget, owned.c_str()), "Could not change a setting");
        break;
    }
    case GP_WIDGET_TOGGLE: {
        if (owned != "0" and owned != "1")
        {
            throw std::invalid_argument{"A toggle only accepts 0 or 1"};
        }
        const int flag = owned == "1" ? 1 : 0;
        check(gp_widget_set_value(widget, &flag), "Could not change a setting");
        break;
    }
    case GP_WIDGET_RANGE: {
        float number{0};
        const auto [end, error] = std::from_chars(owned.data(), owned.data() + owned.size(), number);
        float min{0};
        float max{0};
        float step{0};
        check(gp_widget_get_range(widget, &min, &max, &step), "Could not read a setting range");
        if (error != std::errc{} or end != owned.data() + owned.size() or std::isnan(number) or number < min or
            number > max)
        {
            throw std::invalid_argument{std::format("'{}' is not within {} and {}", owned, min, max)};
        }
        check(gp_widget_set_value(widget, &number), "Could not change a setting");
        break;
    }
    case GP_WIDGET_TEXT:
        check(gp_widget_set_value(widget, owned.c_str()), "Could not change a setting");
        break;
    case GP_WIDGET_DATE:
    case GP_WIDGET_BUTTON:
    case GP_WIDGET_WINDOW:
    case GP_WIDGET_SECTION:
        throw std::invalid_argument{"This setting cannot be changed with a value"};
    }
}
} // namespace Pbox::GPhoto2::Detail
