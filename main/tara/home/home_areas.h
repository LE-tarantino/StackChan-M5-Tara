// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Floors and rooms ("areas") from Home Assistant. The templates run over WebSocket because the same thing requires
// administrator rights over HTTP.
#pragma once
#include "home_state.h"
#include <ArduinoJson.h>

struct HomeArea {
    std::string floor;  // empty = not assigned to a floor
    std::string name;
    std::vector<std::string> entities;
    std::vector<std::string> hidden;  // hidden in Home Assistant
};

std::string templateRequest(int id, const char* text, const std::vector<std::string>* only = nullptr);
// Result of a template that ends with to_json. Home Assistant converts lists on its own, but not texts.
bool templateResult(JsonVariantConst result, JsonDocument& out);

// Asks for all rooms in the order of Home Assistant, with only just for the rooms of these devices
std::string areasRequest(int id, const std::vector<std::string>* only = nullptr);
bool parseAreas(JsonVariantConst result, std::vector<HomeArea>& areas);

// Fills in the rooms and sorts the devices by them. The chosen order is kept within a room, devices without a room
// come last.
void applyAreas(const std::vector<HomeArea>& areas, std::vector<HomeEntity>& entities);

// Selection list of the setup page from the answer to areasRequest() and the text of /api/states. Copes with thousands
// of devices and leaves out hidden ones. Empty if states cannot be read.
std::string deviceChoice(JsonVariantConst areas, std::string&& states);
