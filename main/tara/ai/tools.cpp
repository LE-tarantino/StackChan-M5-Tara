// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "tools.h"
#include <algorithm>

static std::vector<Tool>& list()
{
    static std::vector<Tool> tools;
    return tools;
}

void tools::add(Tool tool)
{
    list().push_back(std::move(tool));
}

const std::vector<Tool>& tools::all()
{
    return list();
}

const Tool* tools::find(const std::string& name)
{
    const auto it = std::ranges::find(list(), name, &Tool::name);
    return it == list().end() ? nullptr : &*it;
}

static bool optional(const ToolParameter& p)
{
    return !std::holds_alternative<std::monostate>(p.usual);
}

static void setUsual(const ToolParameter& p, JsonVariant target)
{
    std::visit([&](const auto& value) {
        if constexpr (!std::is_same_v<std::decay_t<decltype(value)>, std::monostate>) target.set(value);
    }, p.usual);
}

void tools::describe(const Tool& tool, JsonObject schema)
{
    static const char* const TYPES[] = {"string", "integer", "boolean"};
    schema["type"]        = "object";
    JsonObject properties = schema["properties"].to<JsonObject>();
    for (const ToolParameter& p : tool.parameters) {
        JsonObject one = properties[p.name].to<JsonObject>();
        one["type"]    = TYPES[p.type];
        if (p.type == ToolParameter::Number && p.min != INT32_MIN) one["minimum"] = p.min;
        if (p.type == ToolParameter::Number && p.max != INT32_MAX) one["maximum"] = p.max;
        if (optional(p)) {
            setUsual(p, one["default"].to<JsonVariant>());
        } else {
            schema["required"].add(p.name);
        }
    }
}

std::string tools::check(const Tool& tool, JsonObjectConst given, JsonObject checked)
{
    for (const ToolParameter& p : tool.parameters) {
        JsonVariantConst value = given[p.name];
        if (value.isNull()) {
            if (!optional(p)) return "Missing argument: " + p.name;
            setUsual(p, checked[p.name].to<JsonVariant>());
            continue;
        }
        bool fits = false;
        switch (p.type) {
            case ToolParameter::Text: fits = value.is<const char*>(); break;
            case ToolParameter::Switch: fits = value.is<bool>(); break;
            case ToolParameter::Number:
                // Models like to write 30.0
                if (!value.is<float>()) break;
                const double number = value.as<double>();
                if (number < p.min || number > p.max) {
                    return p.name + " must be between " + std::to_string(p.min) + " and " + std::to_string(p.max);
                }
                checked[p.name] = static_cast<int>(number);
                continue;
        }
        if (!fits) return "Wrong type of argument: " + p.name;
        checked[p.name] = value;
    }
    return {};
}
