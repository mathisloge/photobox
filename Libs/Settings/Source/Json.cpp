// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

// The only file that uses C++26 reflection. The settings structs are walked
// member by member, so a new field needs no code here as long as its type is
// one of the types below.

#include "Pbox/Settings/Json.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <format>
#include <meta>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <simdjson.h>

namespace Pbox
{
namespace
{
namespace od = simdjson::ondemand;

template <class T>
constexpr bool kIsVector = false;
template <class T>
constexpr bool kIsVector<std::vector<T>> = true;
template <class T>
constexpr bool kIsOptional = false;
template <class T>
constexpr bool kIsOptional<std::optional<T>> = true;
template <class T>
constexpr bool kIsDuration = false;
template <class Rep, class Period>
constexpr bool kIsDuration<std::chrono::duration<Rep, Period>> = true;

constexpr std::string_view kWholeNumber = "expected a whole number";
constexpr std::string_view kText = "expected text";
constexpr std::string_view kObject = "expected an object";
constexpr std::string_view kDate = "expected a date like 2026-11-14";
constexpr std::string_view kColor = "expected a colour like #RRGGBB";

// A broken file only learns its line at the top, where the document knows how
// far parsing got. A wrong value already knows its field.
struct Failure
{
    std::string field;
    std::string message;
    simdjson::error_code syntax{simdjson::SUCCESS};
};
using Result = std::optional<Failure>;

Failure wrong(std::string field, std::string_view message)
{
    return {.field = std::move(field), .message = std::string{message}, .syntax = simdjson::SUCCESS};
}

Failure broken(simdjson::error_code code)
{
    return {.field = {}, .message = {}, .syntax = code};
}

std::string member(std::string_view path, std::string_view key)
{
    return path.empty() ? std::string{key} : std::format("{}.{}", path, key);
}

// Checking the kind first tells a value of the wrong kind apart from a broken file.
Result expectType(od::value &value, od::json_type expected, const std::string &path, std::string_view message)
{
    od::json_type type{};
    if (const auto error = value.type().get(type))
    {
        return broken(error);
    }
    if (type != expected)
    {
        return wrong(path, message);
    }
    return std::nullopt;
}

std::optional<std::chrono::year_month_day> parseDate(std::string_view text)
{
    if (text.size() != 10 or text[4] != '-' or text[7] != '-')
    {
        return std::nullopt;
    }
    // from_chars would accept a sign, so every other place must be a digit.
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (i != 4 and i != 7 and (text[i] < '0' or text[i] > '9'))
        {
            return std::nullopt;
        }
    }
    const auto number = [&](std::size_t start, std::size_t length) -> std::optional<int> {
        int value{};
        const auto *const first = text.data() + start;
        const auto *const last = first + length;
        const auto [end, error] = std::from_chars(first, last, value);
        return error == std::errc{} and end == last ? std::optional{value} : std::nullopt;
    };
    const auto year = number(0, 4);
    const auto month = number(5, 2);
    const auto day = number(8, 2);
    if (not year or not month or not day)
    {
        return std::nullopt;
    }
    const std::chrono::year_month_day date{std::chrono::year{*year},
                                           std::chrono::month{static_cast<unsigned>(*month)},
                                           std::chrono::day{static_cast<unsigned>(*day)}};
    return date.ok() ? std::optional{date} : std::nullopt;
}

std::optional<Color> parseColor(std::string_view text)
{
    if (text.size() != 7 or text.front() != '#')
    {
        return std::nullopt;
    }
    std::uint32_t rgb{};
    const auto *const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(text.data() + 1, last, rgb, 16);
    return error == std::errc{} and end == last ? std::optional{Color{rgb}} : std::nullopt;
}

// "Automatic" becomes "automatic" and a name like "OnRequest" becomes "on_request",
// so enum values read like the field names around them.
std::string snakeCase(std::string_view name)
{
    std::string result;
    for (const char c : name)
    {
        if (c >= 'A' and c <= 'Z')
        {
            if (not result.empty())
            {
                result += '_';
            }
            result += static_cast<char>(c - 'A' + 'a');
        }
        else
        {
            result += c;
        }
    }
    return result;
}

template <class Enum>
std::string enumChoices()
{
    std::string names;
    template for (constexpr auto kEnumerator : std::define_static_array(std::meta::enumerators_of(^^Enum)))
    {
        names += names.empty() ? "" : ", ";
        names += snakeCase(std::meta::identifier_of(kEnumerator));
    }
    return std::format("expected one of: {}", names);
}

template <class T>
Result read(od::value value, T &out, const std::string &path);

template <class T>
Result readObject(od::object object, T &out, const std::string &path)
{
    static constexpr auto kMembers =
        std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
    std::array<bool, kMembers.size()> seen{};
    for (auto field : object)
    {
        std::string_view key;
        if (const auto error = field.unescaped_key().get(key))
        {
            return broken(error);
        }
        od::value value;
        if (const auto error = field.value().get(value))
        {
            return broken(error);
        }
        const auto field_path = member(path, key);
        bool known{false};
        Result result;
        std::size_t index{0};
        template for (constexpr auto kMember : kMembers)
        {
            if (not known and key == std::meta::identifier_of(kMember))
            {
                known = true;
                result = std::exchange(seen[index], true) ? Result{wrong(field_path, "is set twice")}
                                                          : read(value, out.[:kMember:], field_path);
            }
            ++index;
        }
        if (not known)
        {
            return wrong(field_path, "unknown setting");
        }
        if (result)
        {
            return result;
        }
    }
    return std::nullopt;
}

template <class T>
Result read(od::value value, T &out, const std::string &path)
{
    if constexpr (std::is_same_v<T, bool>)
    {
        if (auto failure = expectType(value, od::json_type::boolean, path, "expected true or false"))
        {
            return failure;
        }
        bool flag{};
        if (const auto error = value.get_bool().get(flag))
        {
            return broken(error);
        }
        out = flag;
    }
    else if constexpr (std::is_same_v<T, std::string>)
    {
        if (auto failure = expectType(value, od::json_type::string, path, kText))
        {
            return failure;
        }
        std::string_view text;
        if (const auto error = value.get_string().get(text))
        {
            return broken(error);
        }
        out = std::string{text};
    }
    else if constexpr (std::is_same_v<T, int>)
    {
        if (auto failure = expectType(value, od::json_type::number, path, kWholeNumber))
        {
            return failure;
        }
        std::int64_t number{};
        if (value.get_int64().get(number) or not std::in_range<int>(number))
        {
            return wrong(path, kWholeNumber);
        }
        out = static_cast<int>(number);
    }
    else if constexpr (kIsDuration<T>)
    {
        if (auto failure = expectType(value, od::json_type::number, path, kWholeNumber))
        {
            return failure;
        }
        // Fractions and numbers too large for the duration end up here.
        std::int64_t count{};
        if (value.get_int64().get(count))
        {
            return wrong(path, kWholeNumber);
        }
        out = T{count};
    }
    else if constexpr (std::is_same_v<T, std::chrono::year_month_day>)
    {
        std::string text;
        if (read(value, text, path))
        {
            return wrong(path, kDate);
        }
        const auto date = parseDate(text);
        if (not date)
        {
            return wrong(path, kDate);
        }
        out = *date;
    }
    else if constexpr (std::is_same_v<T, Color>)
    {
        std::string text;
        if (read(value, text, path))
        {
            return wrong(path, kColor);
        }
        const auto color = parseColor(text);
        if (not color)
        {
            return wrong(path, kColor);
        }
        out = *color;
    }
    else if constexpr (std::is_enum_v<T>)
    {
        std::string text;
        if (auto failure = read(value, text, path))
        {
            return failure->syntax != simdjson::SUCCESS ? failure : Result{wrong(path, enumChoices<T>())};
        }
        bool found{false};
        template for (constexpr auto kEnumerator : std::define_static_array(std::meta::enumerators_of(^^T)))
        {
            if (not found and text == snakeCase(std::meta::identifier_of(kEnumerator)))
            {
                out = [:kEnumerator:];
                found = true;
            }
        }
        if (not found)
        {
            return wrong(path, enumChoices<T>());
        }
    }
    else if constexpr (std::is_same_v<T, std::filesystem::path>)
    {
        std::string text;
        if (auto failure = read(value, text, path))
        {
            return failure;
        }
        out = std::filesystem::path{text};
    }
    else if constexpr (kIsOptional<T>)
    {
        bool null{};
        if (const auto error = value.is_null().get(null))
        {
            return broken(error);
        }
        if (null)
        {
            out.reset();
            return std::nullopt;
        }
        typename T::value_type inner{};
        if (auto failure = read(value, inner, path))
        {
            return failure;
        }
        out = std::move(inner);
    }
    else if constexpr (kIsVector<T>)
    {
        if (auto failure = expectType(value, od::json_type::array, path, "expected a list"))
        {
            return failure;
        }
        od::array array;
        if (const auto error = value.get_array().get(array))
        {
            return broken(error);
        }
        out.clear();
        for (auto element : array)
        {
            od::value item_value;
            if (const auto error = element.get(item_value))
            {
                return broken(error);
            }
            typename T::value_type item{};
            if (auto failure = read(item_value, item, std::format("{}[{}]", path, out.size())))
            {
                return failure;
            }
            out.push_back(std::move(item));
        }
    }
    else if constexpr (std::is_same_v<T, std::map<std::string, std::string>>)
    {
        if (auto failure = expectType(value, od::json_type::object, path, kObject))
        {
            return failure;
        }
        od::object object;
        if (const auto error = value.get_object().get(object))
        {
            return broken(error);
        }
        out.clear();
        for (auto field : object)
        {
            std::string_view key;
            if (const auto error = field.unescaped_key().get(key))
            {
                return broken(error);
            }
            od::value field_value;
            if (const auto error = field.value().get(field_value))
            {
                return broken(error);
            }
            const auto field_path = member(path, key);
            if (out.contains(std::string{key}))
            {
                return wrong(field_path, "is set twice");
            }
            std::string text;
            if (auto failure = read(field_value, text, field_path))
            {
                return failure;
            }
            out.emplace(std::string{key}, std::move(text));
        }
    }
    else if constexpr (std::is_aggregate_v<T>)
    {
        if (auto failure = expectType(value, od::json_type::object, path, kObject))
        {
            return failure;
        }
        od::object object;
        if (const auto error = value.get_object().get(object))
        {
            return broken(error);
        }
        return readObject(object, out, path);
    }
    else
    {
        static_assert(sizeof(T) == 0, "This settings type needs a reader case in Json.cpp");
    }
    return std::nullopt;
}

using Builder = simdjson::builder::string_builder;

template <class T>
void write(Builder &out, const T &value)
{
    if constexpr (std::is_same_v<T, bool>)
    {
        out.append(value);
    }
    else if constexpr (std::is_same_v<T, std::string>)
    {
        out.escape_and_append_with_quotes(value);
    }
    else if constexpr (std::is_same_v<T, int>)
    {
        out.append(static_cast<std::int64_t>(value));
    }
    else if constexpr (kIsDuration<T>)
    {
        out.append(static_cast<std::int64_t>(value.count()));
    }
    else if constexpr (std::is_same_v<T, std::chrono::year_month_day>)
    {
        out.escape_and_append_with_quotes(std::format("{:%F}", value));
    }
    else if constexpr (std::is_same_v<T, Color>)
    {
        // Only the colour bits are written, so the reader always accepts the result.
        out.escape_and_append_with_quotes(std::format("#{:06X}", value.rgb & 0xFFFFFFU));
    }
    else if constexpr (std::is_enum_v<T>)
    {
        template for (constexpr auto kEnumerator : std::define_static_array(std::meta::enumerators_of(^^T)))
        {
            if (value == [:kEnumerator:])
            {
                out.escape_and_append_with_quotes(snakeCase(std::meta::identifier_of(kEnumerator)));
                return;
            }
        }
        throw std::logic_error{"A settings enum holds a value it does not name"};
    }
    else if constexpr (std::is_same_v<T, std::filesystem::path>)
    {
        // Forward slashes on every system, so a hand-edited file looks the same everywhere.
        out.escape_and_append_with_quotes(value.generic_string());
    }
    else if constexpr (kIsOptional<T>)
    {
        if (value.has_value())
        {
            write(out, *value);
        }
        else
        {
            out.append_null();
        }
    }
    else if constexpr (kIsVector<T>)
    {
        out.append('[');
        for (std::size_t i = 0; i < value.size(); ++i)
        {
            if (i > 0)
            {
                out.append(',');
            }
            write(out, value[i]);
        }
        out.append(']');
    }
    else if constexpr (std::is_same_v<T, std::map<std::string, std::string>>)
    {
        out.append('{');
        bool first{true};
        for (const auto &[key, text] : value)
        {
            if (not std::exchange(first, false))
            {
                out.append(',');
            }
            out.escape_and_append_with_quotes(key);
            out.append(':');
            out.escape_and_append_with_quotes(text);
        }
        out.append('}');
    }
    else if constexpr (std::is_aggregate_v<T>)
    {
        out.append('{');
        bool first{true};
        template for (constexpr auto kMember : std::define_static_array(
                          std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked())))
        {
            if (not std::exchange(first, false))
            {
                out.append(',');
            }
            out.escape_and_append_with_quotes(std::meta::identifier_of(kMember));
            out.append(':');
            write(out, value.[:kMember:]);
        }
        out.append('}');
    }
    else
    {
        static_assert(sizeof(T) == 0, "This settings type needs a writer case in Json.cpp");
    }
}

std::string syntaxMessage(simdjson::error_code code)
{
    std::string_view name = simdjson::error_message(code);
    name = name.substr(0, name.find(':'));
    std::string_view hint;
    switch (code)
    {
    case simdjson::EMPTY:
        hint = "the file is empty";
        break;
    case simdjson::INCOMPLETE_ARRAY_OR_OBJECT:
        hint = "the file ends too early, a closing brace or bracket is missing";
        break;
    case simdjson::UNCLOSED_STRING:
        hint = "a text is missing its closing quote";
        break;
    case simdjson::UTF8_ERROR:
        hint = "the file is not valid UTF-8 text";
        break;
    default:
        hint = "the JSON is broken here, look for a missing or extra comma, brace or quote";
        break;
    }
    return std::format("{} ({})", hint, name);
}

// A file that simply ends early has no error position, so its last line with
// content is the best place to look.
int lastLine(std::string_view json)
{
    const auto end = json.find_last_not_of(" \t\r\n");
    const auto content = end == std::string_view::npos ? std::string_view{} : json.substr(0, end + 1);
    return 1 + static_cast<int>(std::ranges::count(content, '\n'));
}

template <class T>
std::expected<T, SettingsProblem> parse(std::string_view json)
{
    const simdjson::padded_string text{json};
    od::parser parser;
    od::document document;
    T settings{};
    // A document whose iteration never started has no position to ask for.
    bool started{false};
    const auto failure = [&]() -> Result {
        if (const auto error = parser.iterate(text).get(document))
        {
            return broken(error);
        }
        started = true;
        od::json_type type{};
        if (const auto error = document.type().get(type))
        {
            return broken(error);
        }
        if (type != od::json_type::object)
        {
            return wrong({}, kObject);
        }
        od::object object;
        if (const auto error = document.get_object().get(object))
        {
            return broken(error);
        }
        if (auto read_failure = readObject(object, settings, {}))
        {
            return read_failure;
        }
        if (not document.at_end())
        {
            return broken(simdjson::TRAILING_CONTENT);
        }
        return std::nullopt;
    }();

    if (not failure)
    {
        return settings;
    }
    if (failure->syntax == simdjson::SUCCESS)
    {
        return std::unexpected(
            SettingsProblem{.file = {}, .line = std::nullopt, .field = failure->field, .message = failure->message});
    }
    // A file that fails before parsing starts, for example because it is empty
    // or not UTF-8, has no position, so the problem names no line.
    std::optional<int> line;
    const char *location{};
    // simdjson places an unfinished object at its opening brace, but the place
    // to look is where the file stops.
    if (started and failure->syntax != simdjson::INCOMPLETE_ARRAY_OR_OBJECT and
        document.current_location().get(location) == simdjson::SUCCESS)
    {
        line = 1 + static_cast<int>(std::count(text.data(), location, '\n'));
    }
    else if (started)
    {
        line = lastLine(json);
    }
    return std::unexpected(
        SettingsProblem{.file = {}, .line = line, .field = {}, .message = syntaxMessage(failure->syntax)});
}

template <class T>
std::string serialize(const T &settings)
{
    Builder builder;
    write(builder, settings);
    std::string_view compact;
    simdjson::dom::parser parser;
    simdjson::dom::element root;
    // The builder's own output always parses, so a failure here is a bug in this file.
    if (builder.view().get(compact) or parser.parse(compact).get(root))
    {
        throw std::logic_error{"The settings writer produced broken JSON"};
    }
    return simdjson::prettify(root) + '\n';
}
} // namespace

std::expected<BoxSettings, SettingsProblem> parseBoxSettings(std::string_view json)
{
    return parse<BoxSettings>(json);
}

std::optional<std::string> adminPinOf(std::string_view json)
{
    const simdjson::padded_string text{json};
    od::parser parser;
    od::document document;
    od::object object;
    if (parser.iterate(text).get(document) or document.get_object().get(object))
    {
        return std::nullopt;
    }
    // Only this one field is read, so a mistake elsewhere in the file does not hide the PIN.
    std::string_view pin;
    const auto error = object.find_field_unordered("admin_pin").get_string().get(pin);
    if (error == simdjson::NO_SUCH_FIELD)
    {
        return std::string{};
    }
    if (error)
    {
        return std::nullopt;
    }
    return std::string{pin};
}

std::expected<EventSettings, SettingsProblem> parseEventSettings(std::string_view json)
{
    return parse<EventSettings>(json);
}

std::string toJson(const BoxSettings &settings)
{
    return serialize(settings);
}

std::string toJson(const EventSettings &settings)
{
    return serialize(settings);
}
} // namespace Pbox
