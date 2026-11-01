// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Devices/EspHome/EventStream.hpp"
#include <utility>
#include <simdjson.h>

namespace Pbox
{
namespace
{
// ESPHome's largest events, the first ping with the device's details, stay far below this.
constexpr std::size_t kMaxEvent = 64 * 1024;

std::string_view afterField(std::string_view text, std::string_view field)
{
    auto rest = text.substr(field.size());
    // The space after the colon is optional in the event stream format.
    if (rest.starts_with(' '))
    {
        rest.remove_prefix(1);
    }
    return rest;
}

std::optional<StateEvent> parseState(std::string_view json)
{
    simdjson::ondemand::parser parser;
    const simdjson::padded_string padded{json};
    auto document = parser.iterate(padded);
    simdjson::ondemand::object object;
    if (document.get_object().get(object))
    {
        return std::nullopt;
    }
    StateEvent event;
    std::string_view text;
    // Devices from 2026.1.3 to 2026.8 send the new form as name_id and keep the old one in id.
    if (not object["name_id"].get_string().get(text))
    {
        event.id = std::string{text};
    }
    else if (not object["id"].get_string().get(text))
    {
        event.id = std::string{text};
    }
    else
    {
        return std::nullopt;
    }
    bool value{};
    if (not object["value"].get_bool().get(value))
    {
        event.value = value;
    }
    return event;
}
} // namespace

void EventStreamParser::feed(std::string_view chunk)
{
    // The rest of a line that was too long is thrown away up to its end.
    if (skipping_line_)
    {
        const auto end = chunk.find('\n');
        if (end == std::string_view::npos)
        {
            return;
        }
        chunk.remove_prefix(end + 1);
        skipping_line_ = false;
    }
    partial_.append(chunk);
    std::size_t start = 0;
    for (auto end = partial_.find('\n', start); end != std::string::npos; end = partial_.find('\n', start))
    {
        std::string_view text{partial_.data() + start, end - start};
        if (text.ends_with('\r'))
        {
            text.remove_suffix(1);
        }
        line(text);
        start = end + 1;
    }
    partial_.erase(0, start);
    if (partial_.size() > kMaxEvent)
    {
        partial_.clear();
        oversized_ = true;
        skipping_line_ = true;
    }
}

std::vector<StateEvent> EventStreamParser::take()
{
    return std::exchange(ready_, {});
}

std::size_t EventStreamParser::malformed() const noexcept
{
    return malformed_;
}

void EventStreamParser::line(std::string_view text)
{
    if (text.empty())
    {
        dispatch();
    }
    else if (text.starts_with("event:"))
    {
        event_ = std::string{afterField(text, "event:")};
    }
    else if (text.starts_with("data:"))
    {
        const auto data = afterField(text, "data:");
        if (data_.size() + data.size() >= kMaxEvent)
        {
            data_.clear();
            oversized_ = true;
            return;
        }
        if (not data_.empty())
        {
            data_ += '\n';
        }
        data_ += data;
    }
}

void EventStreamParser::dispatch()
{
    if (std::exchange(oversized_, false))
    {
        ++malformed_;
    }
    else if (event_ == "state" and not data_.empty())
    {
        if (auto state = parseState(data_))
        {
            ready_.push_back(std::move(*state));
        }
        else
        {
            ++malformed_;
        }
    }
    event_.clear();
    data_.clear();
}
} // namespace Pbox
