// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// What the AI can do besides talking. Everything is added before the assistant starts and never changes afterwards.
#pragma once
#include <ArduinoJson.h>
#include <functional>
#include <string>
#include <variant>
#include <vector>

struct ToolParameter {
    enum Type { Text, Number, Switch };
    std::string name;
    Type type;
    // Without a value here the AI has to give one
    std::variant<std::monostate, bool, int, const char*> usual = {};
    int min = INT32_MIN, max = INT32_MAX;  // only for numbers
};

struct Tool {
    using Stop = std::function<bool()>;

    std::string name;  // letters, digits, _ and -, at most 64
    std::string description;
    std::vector<ToolParameter> parameters;
    // In the main task of the assistant. All parameters are there and valid. Returns what the AI gets to read.
    std::function<std::string(JsonObjectConst)> run;

    // Has an effect that text from outside must not trigger
    bool changes = false;
    // The result contains text from outside
    bool foreign = false;
    // Asked before in another task, may take long. Returns the reason if it must not run. stop: nobody is waiting any more
    std::function<std::string(JsonObjectConst, const Stop&)> refuse = {};
};

namespace tools {

void add(Tool tool);
const std::vector<Tool>& all();
const Tool* find(const std::string& name);

// The parameters as JSON schema
void describe(const Tool& tool, JsonObject schema);
// Takes over the known parameters and adds the usual values. Returns what is wrong, otherwise nothing.
std::string check(const Tool& tool, JsonObjectConst given, JsonObject checked);

}  // namespace tools

// Implemented in the files of the same name
void robotToolsAdd();     // the device itself: status, volume, brightness, head, reminders
void externalToolsAdd();  // messages, printer and the chosen devices of Home Assistant
