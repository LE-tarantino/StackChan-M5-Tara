// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "home_pages.h"
#include "ui/choice_icons.h"
#include <algorithm>

static void nameAfterRoom(HomePage& page, const std::vector<HomeEntity>& entities)
{
    const std::string* room = nullptr;
    for (int index : page.tile) {
        if (index < 0) continue;
        if (room && *room != entities[index].room) return;
        room = &entities[index].room;
    }
    if (!room) return;
    page.title  = *room;
    page.noRoom = room->empty();
}

// The same as homeSuggestion() in setup_page.html
static std::vector<HomePage> suggestion(const std::vector<HomeEntity>& entities)
{
    struct Range {
        size_t first, count;
    };
    std::vector<Range> rooms;
    for (size_t i = 0; i < entities.size(); i++) {
        if (!i || entities[i].room != entities[i - 1].room) rooms.push_back({i, 0});
        rooms.back().count++;
    }
    std::vector<HomePage> pages;
    if (entities.size() <= HOME_TILES) {
        rooms.assign(1, {0, entities.size()});
    } else if (rooms.size() > 1) {
        // Favorites: the first device of every room that can be switched, then the second ones and so on
        HomePage page;
        int used = 0;
        for (size_t round = 0; round < entities.size() && used < HOME_TILES; round++) {
            for (const Range& room : rooms) {
                size_t nth = 0;
                for (size_t i = room.first; i < room.first + room.count && used < HOME_TILES; i++) {
                    if (homeAction(entities[i]) == HomeAction::None || nth++ != round) continue;
                    page.tile[used++] = i;
                    break;
                }
            }
        }
        if (used) pages.push_back(page);
    }
    // If there are too many, every room gets just one page. The list at the end has everything.
    size_t needed = pages.size() + 1;
    for (const Range& room : rooms) needed += (room.count + HOME_TILES - 1) / HOME_TILES;
    for (const Range& room : rooms) {
        const size_t count = needed > MAX_HOME_PAGES ? std::min<size_t>(room.count, HOME_TILES) : room.count;
        for (size_t i = 0; i < count && pages.size() < MAX_HOME_PAGES - 1; i += HOME_TILES) {
            HomePage page;
            for (size_t k = 0; k < HOME_TILES && i + k < count; k++) page.tile[k] = room.first + i + k;
            nameAfterRoom(page, entities);
            pages.push_back(page);
        }
    }
    pages.push_back({.list = true});
    return pages;
}

std::vector<HomePage> homePages(const std::string& choice, const std::vector<HomeEntity>& entities)
{
    std::vector<HomePage> pages;
    JsonDocument doc;
    if (choice.empty() || deserializeJson(doc, choice)) return suggestion(entities);
    for (JsonVariantConst item : doc.as<JsonArrayConst>()) {
        if (pages.size() >= MAX_HOME_PAGES) break;
        HomePage page{.list = !item.is<JsonArrayConst>()};
        bool any = false;
        for (int k = 0; k < HOME_TILES && !page.list; k++) {
            const int stored = item[k + 1] | 0, number = stored % HOME_ICON;
            page.icon[k] = std::min(stored / HOME_ICON, CHOICE_ICONS);
            for (size_t i = 0; number && i < entities.size(); i++) {
                if (entities[i].number == number) page.tile[k] = i;
            }
            any |= page.tile[k] >= 0;
        }
        const bool twice = page.list && std::any_of(pages.begin(), pages.end(), [](const HomePage& p) { return p.list; });
        if (twice || (!page.list && !any)) continue;
        if (!page.list) {
            page.title = item[0] | "";
            if (page.title.empty()) nameAfterRoom(page, entities);
        }
        pages.push_back(std::move(page));
    }
    return pages.empty() ? suggestion(entities) : pages;
}

bool renumberHomePages(JsonVariantConst in, const std::vector<int>& number, std::string& out)
{
    out.clear();
    if (in.isNull()) return true;
    if (!in.is<JsonArrayConst>() || in.size() > MAX_HOME_PAGES) return false;
    if (in.size() == 0) return true;
    JsonDocument doc;
    JsonArray pages = doc.to<JsonArray>();
    for (JsonVariantConst item : in.as<JsonArrayConst>()) {
        if (item.is<int>() && item.as<int>() == 0) {
            pages.add(0);
            continue;
        }
        if (!item.is<JsonArrayConst>() || !item[0].is<const char*>() || item.size() > HOME_TILES + 1) return false;
        const std::string title = item[0].as<const char*>();
        if (title.size() > MAX_HOME_TITLE ||
            std::any_of(title.begin(), title.end(), [](unsigned char c) { return c < ' '; })) {
            return false;
        }
        std::vector<int> tiles;
        for (size_t i = 1; i < item.size(); i++) {
            const int stored = item[i] | -1, n = stored % HOME_ICON, icon = stored / HOME_ICON;
            if (stored < 0 || n > static_cast<int>(number.size()) || icon > CHOICE_ICONS) return false;
            const int now = n ? number[n - 1] : 0;
            tiles.push_back(now ? now + icon * HOME_ICON : 0);
        }
        while (!tiles.empty() && !tiles.back()) tiles.pop_back();
        JsonArray page = pages.add<JsonArray>();
        page.add(title);
        for (int n : tiles) page.add(n);
    }
    serializeJson(doc, out);
    return out.size() <= MAX_HOME_CHOICE;
}
