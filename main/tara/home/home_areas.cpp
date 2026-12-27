// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "home_areas.h"
#include "core/big_json.h"
#include <algorithm>
#include <cstring>
#include <unordered_map>

// Home Assistant has floors since 2024.4, without them there are only rooms. floor_id() does not accept the ID of an
// area, hence the way through floor_areas().
static const char* const AREAS =
    "{% set n = namespace(l=[], rest=areas() | list) %}"
    "{% for f in (floors() | list if floors is defined else []) + [none] %}"
    "{% set here = n.rest if f is none else floor_areas(f) | list %}"
    "{% for a in areas() if a in here %}"
    "{% set n.rest = n.rest | reject('eq', a) | list %}"
    "{% set e = area_entities(a) %}"
    "{% if only is defined %}{% set e = e | select('in', only) | list %}{% endif %}"
    "{% if e %}{% set n.l = n.l + [[floor_name(f) if f else '', area_name(a), e | reject('is_hidden_entity') | list, "
    "e | select('is_hidden_entity') | list]] %}{% endif %}"
    "{% endfor %}{% endfor %}{{ n.l | to_json }}";

std::string templateRequest(int id, const char* text, const std::vector<std::string>* only)
{
    JsonDocument doc;
    doc["id"]       = id;
    doc["type"]     = "render_template";
    doc["template"] = text;
    if (only) {
        JsonArray list = doc["variables"]["only"].to<JsonArray>();
        for (const auto& entity : *only) list.add(entity);
    }
    std::string out;
    serializeJson(doc, out);
    return out;
}

bool templateResult(JsonVariantConst result, JsonDocument& out)
{
    if (result.is<const char*>()) return !deserializeJson(out, result.as<const char*>());
    out.set(result);
    return !result.isNull();
}

std::string areasRequest(int id, const std::vector<std::string>* only)
{
    return templateRequest(id, AREAS, only);
}

bool parseAreas(JsonVariantConst result, std::vector<HomeArea>& areas)
{
    JsonDocument doc;
    if (!templateResult(result, doc) || !doc.is<JsonArray>()) return false;
    areas.clear();
    for (JsonArrayConst item : doc.as<JsonArrayConst>()) {
        HomeArea area{item[0] | "", item[1] | "", {}, {}};
        for (JsonVariantConst id : item[2].as<JsonArrayConst>()) area.entities.push_back(id | "");
        for (JsonVariantConst id : item[3].as<JsonArrayConst>()) area.hidden.push_back(id | "");
        if (!area.name.empty()) areas.push_back(std::move(area));
    }
    return true;
}

void applyAreas(const std::vector<HomeArea>& areas, std::vector<HomeEntity>& entities)
{
    std::unordered_map<std::string, size_t> rank;
    for (size_t i = 0; i < areas.size(); i++) {
        for (const auto* list : {&areas[i].entities, &areas[i].hidden}) {
            for (const auto& id : *list) rank.emplace(id, i);
        }
    }
    auto rankOf = [&](const HomeEntity& e) {
        const auto it = rank.find(e.entity);
        return it == rank.end() ? areas.size() : it->second;
    };
    for (HomeEntity& e : entities) {
        const size_t at = rankOf(e);
        e.room          = at < areas.size() ? areas[at].name : "";
        e.floor         = at < areas.size() ? areas[at].floor : "";
    }
    std::stable_sort(entities.begin(), entities.end(),
                     [&](const HomeEntity& a, const HomeEntity& b) { return rankOf(a) < rankOf(b); });
}

static bool usefulDomain(const char* entity)
{
    static const char* const DOMAINS[] = {"light", "switch", "input_boolean", "fan", "cover", "media_player", "humidifier",
                                          "automation", "scene", "script", "button", "input_button", "sensor",
                                          "binary_sensor", "climate", "weather", "person", "lock"};
    const std::string domain(entity, strcspn(entity, "."));
    for (const char* d : DOMAINS) {
        if (domain == d) return true;
    }
    return false;
}

std::string deviceChoice(JsonVariantConst areas, std::string&& states)
{
    static constexpr int NO_ROOM = -1, HIDDEN = -2;
    struct Place {
        const char* entity;  // belongs to the document areas
        int room;
    };
    auto before = [](const Place& a, const Place& b) { return strcmp(a.entity, b.entity) < 0; };
    std::vector<Place> places;
    size_t count = 0;
    for (JsonArrayConst item : areas.as<JsonArrayConst>()) count += item[2].size() + item[3].size();
    places.reserve(count);

    JsonDocument rooms;
    rooms.to<JsonArray>();
    for (JsonArrayConst item : areas.as<JsonArrayConst>()) {
        const char* name = item[1] | "";
        if (!*name) continue;
        const int index = rooms.size();
        JsonArray room  = rooms.add<JsonArray>();
        room.add(name);
        room.add(item[0] | "");
        for (JsonVariantConst id : item[2].as<JsonArrayConst>()) places.push_back({id | "", index});
        for (JsonVariantConst id : item[3].as<JsonArrayConst>()) places.push_back({id | "", HIDDEN});
    }
    std::sort(places.begin(), places.end(), before);

    JsonDocument filter, doc(bigJson());
    filter[0]["entity_id"]                   = true;
    filter[0]["attributes"]["friendly_name"] = true;
    if (deserializeJson(doc, states, DeserializationOption::Filter(filter)) || !doc.is<JsonArray>()) return {};
    states = {};  // may be larger than a megabyte

    std::string out, text;
    serializeJson(rooms, out);
    out.insert(0, "{\"rooms\":");
    out += ",\"devices\":[";
    bool first = true;
    for (JsonObjectConst item : doc.as<JsonArrayConst>()) {
        const char* id = item["entity_id"] | "";
        if (!usefulDomain(id)) continue;
        const auto at  = std::lower_bound(places.begin(), places.end(), Place{id, NO_ROOM}, before);
        const int room = at != places.end() && !strcmp(at->entity, id) ? at->room : NO_ROOM;
        if (room == HIDDEN) continue;
        JsonDocument row;
        row.add(id);
        row.add(item["attributes"]["friendly_name"] | id);
        if (room != NO_ROOM) row.add(room);
        serializeJson(row, text);
        if (!first) out += ',';
        first = false;
        out += text;
        text.clear();
    }
    return out + "]}";
}
