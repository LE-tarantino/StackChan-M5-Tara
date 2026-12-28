// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Pages of the Home Assistant app: tiles in fixed places, or the list of all rooms.
//
// Without a choice of the user the pages are suggested: favorites, the rooms, the list. The choice is stored as JSON, one
// entry per page: 0 = the list, otherwise ["title", device, ...] with as many devices as the layout has tiles. With another
// layout than the usual six tiles, ["title", layout] stands in place of the title. A device is its number in
// Config::haDevices counted from 1, plus HOME_ICON times the number of its icon if one was chosen. 0 = empty place, empty
// places at the end are left out. A device with a caption of its own is [number, "caption"]. Without a title the page is
// named after the room of its devices.
#pragma once
#include "home_state.h"
#include <ArduinoJson.h>

constexpr int HOME_TILES        = 6;     // the most on one page
constexpr int HOME_ICON         = 1000;  // more than there can be devices
constexpr size_t MAX_HOME_PAGES = 12;
constexpr size_t MAX_HOME_TITLE = 60, MAX_HOME_CHOICE = 6000;  // bytes

// Place of a tile on the display
struct HomeCell {
    int x, y, w, h;
};

struct HomeLayout {
    int tiles;
    HomeCell cell[HOME_TILES];
};

// The same as LAYOUTS in setup_page.html. The number of a layout is stored, so new ones only go to the end.
constexpr HomeLayout HOME_LAYOUTS[] = {
    {6, {{8, 28, 150, 57}, {162, 28, 150, 57}, {8, 89, 150, 57}, {162, 89, 150, 57}, {8, 150, 150, 57}, {162, 150, 150, 57}}},
    {1, {{8, 28, 304, 180}}},
    {2, {{8, 28, 150, 180}, {162, 28, 150, 180}}},                      // side by side
    {2, {{8, 28, 304, 88}, {8, 120, 304, 88}}},                         // one above the other
    {3, {{8, 28, 150, 180}, {162, 28, 150, 88}, {162, 120, 150, 88}}},  // the first one large, on the left
    {3, {{162, 28, 150, 180}, {8, 28, 150, 88}, {8, 120, 150, 88}}},    // the first one large, on the right
    {4, {{8, 28, 150, 88}, {162, 28, 150, 88}, {8, 120, 150, 88}, {162, 120, 150, 88}}},
};

struct HomePage {
    bool list = false;
    int layout = 0;              // in HOME_LAYOUTS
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
