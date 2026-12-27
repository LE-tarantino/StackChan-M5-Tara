// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Pages of the Home Assistant app: tiles in fixed places, or the list of all rooms.
//
// Without a choice of the user the pages are suggested: favorites, the rooms, the list. The choice is stored as JSON, one
// entry per page: 0 = the list, otherwise ["title", device, ...] with up to HOME_TILES devices. A device is its number in
// Config::haDevices counted from 1, plus HOME_ICON times the number of its icon if one was chosen. 0 = empty place, empty
// places at the end are left out. A device with a caption of its own is [number, "caption"]. Without a title the page is
// named after the room of its devices.
#pragma once
#include "home_state.h"
#include <ArduinoJson.h>

constexpr int HOME_TILES        = 6;
constexpr int HOME_ICON         = 100;  // more than there can be devices
constexpr size_t MAX_HOME_PAGES = 12;
constexpr size_t MAX_HOME_TITLE = 60, MAX_HOME_CHOICE = 1400;  // bytes

struct HomePage {
    bool list = false;
    std::string title;           // empty = no title of its own and devices from several rooms
    bool noRoom          = false;  // all its devices are without a room
    int tile[HOME_TILES] = {-1, -1, -1, -1, -1, -1};  // index of the device, -1 = empty
    int icon[HOME_TILES] = {};     // from 1, see ui/choice_icons.h, 0 = none
    std::string caption[HOME_TILES];  // empty = the name from Home Assistant
};

// Pages for these devices, which must be sorted by room. Never empty.
std::vector<HomePage> homePages(const std::string& choice, const std::vector<HomeEntity>& entities);

// Checks a choice and replaces every device number n by number[n - 1], 0 = the device no longer exists.
// false = not valid. out stays empty if there are no pages.
bool renumberHomePages(JsonVariantConst in, const std::vector<int>& number, std::string& out);
