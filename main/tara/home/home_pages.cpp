// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "home_pages.h"
#include "ui/choice_icons.h"
#include <algorithm>
#include <iterator>

// A place is a number or [number, "caption"], a title is a text or ["text", layout]
static JsonVariantConst firstOf(JsonVariantConst value)
{
    return value.is<JsonArrayConst>() ? value[0] : value;
}

// Titles and captions
static bool validText(const std::string& text)
{
    return text.size() <= MAX_HOME_TITLE && std::none_of(text.begin(), text.end(), [](unsigned char c) { return c < ' '; });
}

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
        const int layout = item[0][1] | 0;
        if (layout > 0 && layout < static_cast<int>(std::size(HOME_LAYOUTS))) page.layout = layout;
        bool any = false;
        for (int k = 0; k < HOME_LAYOUTS[page.layout].tiles && !page.list; k++) {
            const int stored = firstOf(item[k + 1]) | 0, number = stored % HOME_ICON;
            page.icon[k] = std::min(stored / HOME_ICON, CHOICE_ICONS);
            for (size_t i = 0; number && i < entities.size(); i++) {
                if (entities[i].number == number) page.tile[k] = i;
            }
            page.caption[k] = item[k + 1][1] | "";
            any |= page.tile[k] >= 0;
        }
        const bool twice = page.list && std::any_of(pages.begin(), pages.end(), [](const HomePage& p) { return p.list; });
        if (twice || (!page.list && !any)) continue;
        if (!page.list) {
            page.title = firstOf(item[0]) | "";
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
        if (!item.is<JsonArrayConst>() || !firstOf(item[0]).is<const char*>()) return false;
        const bool usual = !item[0].is<JsonArrayConst>();
        const int layout = usual ? 0 : item[0][1] | -1;
        if (!usual && item[0].size() != 2) return false;
        if (layout < 0 || layout >= static_cast<int>(std::size(HOME_LAYOUTS))) return false;
        if (static_cast<int>(item.size()) > HOME_LAYOUTS[layout].tiles + 1) return false;
        const std::string title = firstOf(item[0]).as<const char*>();
        if (!validText(title)) return false;
        struct Place {
            int stored;
            std::string caption;
        };
        std::vector<Place> tiles;
        for (size_t i = 1; i < item.size(); i++) {
            const JsonVariantConst place = item[i];
            if (place.is<JsonArrayConst>() && (place.size() != 2 || !place[1].is<const char*>())) return false;
            const std::string caption = place[1] | "";
            const int stored = firstOf(place) | -1, n = stored % HOME_ICON, icon = stored / HOME_ICON;
            if (stored < 0 || n > static_cast<int>(number.size()) || icon > CHOICE_ICONS || !validText(caption)) return false;
            const int now = n ? number[n - 1] : 0;
            tiles.push_back(now ? Place{now + icon * HOME_ICON, caption} : Place{0, ""});
        }
        while (!tiles.empty() && !tiles.back().stored) tiles.pop_back();
        JsonArray page = pages.add<JsonArray>();
        if (layout) {
            JsonArray head = page.add<JsonArray>();
            head.add(title);
            head.add(layout);
        } else {
            page.add(title);
        }
        for (const Place& tile : tiles) {
            if (tile.caption.empty()) {
                page.add(tile.stored);
            } else {
                JsonArray place = page.add<JsonArray>();
                place.add(tile.stored);
                place.add(tile.caption);
            }
        }
    }
    serializeJson(doc, out);
    return out.size() <= MAX_HOME_CHOICE;
}
