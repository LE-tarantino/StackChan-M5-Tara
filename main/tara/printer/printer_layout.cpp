// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "printer_layout.h"
#include "ui/choice_icons.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <set>

static constexpr size_t MAX_NAME          = sizeof(Value::name) - 1;
static const char UNITS[]                 = "ntfpb";  // in the order of Unit
static const char PAGE_TYPES[]            = "jhrfa";  // in the order of PageType
static const char* const JOB_ITEMS[]      = {"", "speed", "layer", "elapsed", "left", "end"};  // in the order of JobItem
static const char* const KEYS[]           = {"", "light", "start", "pause", "stop"};            // in the order of Key
static const char* const LED_TYPES[]      = {"led", "neopixel", "dotstar", "pca9533", "pca9632"};

/* ---------------------------------- Names ---------------------------------- */

static std::string lower(std::string text)
{
    for (char& c : text) c = tolower(static_cast<unsigned char>(c));
    return text;
}

static bool hasType(const std::string& object, const char* type)
{
    const size_t n = strlen(type);
    return object.compare(0, n, type) == 0 && object.size() > n && object[n] == ' ';
}

// "fan_generic Exhaust_Fan" -> "exhaust_fan"
static std::string ownName(const std::string& object)
{
    const size_t space = object.find(' ');
    return lower(space == std::string::npos ? object : object.substr(space + 1));
}

static bool hasPart(const std::string& name, std::initializer_list<const char*> parts)
{
    return std::any_of(parts.begin(), parts.end(), [&](const char* p) { return name.find(p) != std::string::npos; });
}

// Whole words only: "led" is also part of "enabled"
static bool hasWord(const std::string& name, std::initializer_list<const char*> words)
{
    std::string word;
    for (size_t i = 0; i <= name.size(); i++) {
        if (i < name.size() && isalpha(static_cast<unsigned char>(name[i]))) {
            word += name[i];
        } else {
            if (std::any_of(words.begin(), words.end(), [&](const char* w) { return word == w; })) return true;
            word.clear();
        }
    }
    return false;
}

// Cuts between two characters, never inside one
static std::string shortened(std::string text, size_t size)
{
    if (text.size() <= size) return text;
    while (size > 0 && (text[size] & 0xC0) == 0x80) size--;
    text.resize(size);
    return text;
}

// "fan_generic nevermore_fan" -> "nevermore fan"
static std::string readableName(const std::string& object, const std::string& path)
{
    const size_t space = object.find(' ');
    std::string name   = space == std::string::npos ? object : object.substr(space + 1);
    if (path != "temperature" && path != "speed" && path != "value") name = path;
    for (char& c : name) {
        if (c == '_') c = ' ';
    }
    return shortened(name, MAX_NAME);
}

/* --------------------------------- Recognition --------------------------------- */

bool parseObjects(const char* json, size_t len, std::vector<std::string>& objects)
{
    objects.clear();
    JsonDocument doc;
    if (deserializeJson(doc, json, len)) return false;
    for (JsonVariantConst o : doc["result"]["objects"].as<JsonArrayConst>()) {
        if (o.is<const char*>()) objects.push_back(o);
    }
    return std::find(objects.begin(), objects.end(), "toolhead") != objects.end();
}

using Matches = std::function<bool(const std::string&)>;

// The name if it is listed, otherwise the result of the search
static std::string preferred(const std::vector<std::string>& objects, const char* name, const std::string& otherwise)
{
    return std::find(objects.begin(), objects.end(), name) != objects.end() ? name : otherwise;
}

// First object of one of the types, the order of the types counts first
static std::string findObject(const std::vector<std::string>& objects, std::initializer_list<const char*> types,
                        const Matches& matches)
{
    for (const char* type : types) {
        for (const auto& o : objects) {
            if (hasType(o, type) && matches(ownName(o))) return o;
        }
    }
    return "";
}

static std::string findLight(const std::vector<std::string>& objects)
{
    auto light = [](const std::string& n) {
        return hasPart(n, {"chamber", "cavity", "enclosure", "light", "lamp"}) || hasWord(n, {"case"});
    };
    for (const char* type : LED_TYPES) {
        if (auto o = findObject(objects, {type}, light); !o.empty()) return o;
    }
    return findObject(objects, {"output_pin"},
                [](const std::string& n) { return hasPart(n, {"light", "lamp"}) || hasWord(n, {"led", "leds"}); });
}

static void findSpools(const std::vector<std::string>& objects, PrinterLayout& layout)
{
    auto listed = [&](const char* name) { return std::find(objects.begin(), objects.end(), name) != objects.end(); };
    if (listed("print_task_config")) {
        layout.source = SpoolSource::U1;
        for (const auto& o : objects) {
            if (hasType(o, "filament_feed")) layout.spoolObjects.push_back(o);
        }
        return;
    }
    if (listed("mmu")) {
        layout.source = SpoolSource::HappyHare;
        return;
    }
    for (const auto& o : objects) {
        if (hasType(o, "AFC_stepper") || hasType(o, "AFC_lane")) layout.spoolObjects.push_back(o);
    }
    if (!layout.spoolObjects.empty()) {
        layout.source = SpoolSource::Afc;
        return;
    }
    for (int i = 0; i < MAX_SPOOLS; i++) {
        const std::string tool = "t" + std::to_string(i);
        const std::string o    = findObject(objects, {"gcode_macro"}, [&](const std::string& n) { return n == tool; });
        if (!o.empty()) layout.spoolObjects.push_back(o);
    }
    layout.source = layout.spoolObjects.empty() ? SpoolSource::Spoolman : SpoolSource::Macros;
}

PrinterLayout detectLayout(const std::vector<std::string>& objects)
{
    PrinterLayout layout;
    auto listed = [&](const std::string& name) { return std::find(objects.begin(), objects.end(), name) != objects.end(); };
    // Klipper calls the heads extruder, extruder1, extruder2 ... without a gap
    for (int i = 0; i < MAX_NOZZLES; i++) {
        const std::string name = "extruder" + (i ? std::to_string(i) : "");
        if (!listed(name)) break;
        layout.heads.push_back({name, ""});
    }
    layout.extruders = layout.heads.size();

    auto add = [&](const std::string& object, const char* path, Unit unit, Role role) {
        if (!object.empty()) {
            layout.readings.push_back({object, path, unit, role == Role::None ? readableName(object, path) : "", role});
        }
    };
    auto inside = [](const std::string& n) { return hasPart(n, {"chamber", "cavity", "enclosure"}); };
    if (listed("heater_bed")) add("heater_bed", "temperature", Unit::Degree, Role::Bed);
    // A heater also tells its target. Otherwise the name of the Snapmaker U1 comes first
    std::string chamber = findObject(objects, {"heater_generic"}, inside);
    if (chamber.empty()) {
        chamber = preferred(objects, "temperature_sensor cavity",
                            findObject(objects, {"temperature_sensor", "temperature_fan"}, inside));
    }
    add(chamber, "temperature", Unit::Degree, Role::Chamber);

    // Some printers cool the part with a freely named fan
    std::string part = listed("fan") ? "fan" : "";
    for (const Matches& m : {Matches([](const std::string& n) { return n == "cooling_fan" || hasWord(n, {"part"}); }),
                             Matches([](const std::string& n) { return n == "fan0"; })}) {
        if (part.empty()) part = findObject(objects, {"fan_generic"}, m);
    }
    add(part, "speed", Unit::Fraction, Role::PartFan);
    const std::string housing = preferred(objects, "fan_generic cavity_fan",
        findObject(objects, {"fan_generic", "temperature_fan", "heater_fan", "controller_fan"}, [&](const std::string& n) {
            return inside(n) || hasPart(n, {"exhaust", "nevermore", "filter"}) || hasWord(n, {"case"});
        }));
    add(housing, "speed", Unit::Fraction, Role::ChamberFan);
    // More fans as long as there is room in the row. The ones of the Snapmaker U1 are all known.
    const size_t row = listed("print_task_config") ? 0 : 5;
    for (const auto& o : objects) {
        if (layout.readings.size() >= row) break;
        if (hasType(o, "fan_generic") && o != part && o != housing) add(o, "speed", Unit::Fraction, Role::None);
    }

    layout.light = preferred(objects, "led cavity_led", findLight(objects));
    findSpools(objects, layout);
    return layout;
}

PrinterLayout guessLayout()
{
    PrinterLayout layout =
        detectLayout({"extruder", "extruder1", "extruder2", "extruder3", "heater_bed", "fan",
                      "temperature_sensor cavity", "fan_generic cavity_fan", "led cavity_led", "print_task_config",
                      "filament_feed left", "filament_feed right"});
    layout.guessed = true;
    return layout;
}

uint32_t PrinterLayout::id() const
{
    JsonDocument doc;
    describeLayout(*this, doc.to<JsonObject>());
    std::string text;
    serializeJson(doc, text);
    return static_cast<uint32_t>(std::hash<std::string>()(text + choice));
}

/* ------------------------------ Choice of the user ------------------------------ */

// Characters that would end a text or a line of G-code are not allowed
static bool validText(const char* text, size_t max)
{
    if (!text || strlen(text) > max) return false;
    for (const char* c = text; *c; c++) {
        if (static_cast<unsigned char>(*c) < ' ' || *c == '"' || *c == '\\') return false;
    }
    return true;
}

static bool validObject(JsonVariantConst v)
{
    const char* text = v | static_cast<const char*>(nullptr);
    return validText(text, 63) && *text && !strchr(text, '|');
}

static bool validPath(JsonVariantConst v)
{
    const char* text = v | static_cast<const char*>(nullptr);
    if (!validText(text, 63) || !*text) return false;
    return std::all_of(text, text + strlen(text), [](unsigned char c) { return isalnum(c) || c == '_' || c == '.'; });
}

// Position in a list of names, -1 = not in it
template <size_t N>
static int indexOf(const char* const (&names)[N], const char* text)
{
    for (size_t i = 0; text && i < N; i++) {
        if (!strcmp(names[i], text)) return i;
    }
    return -1;
}

static bool copyName(JsonVariantConst v, JsonArray out)
{
    const char* text = v | "";
    if (!validText(text, 100)) return false;
    return out.add(shortened(text, MAX_NAME));
}

// Every character counts in the small memory
static void dropEmptyEnd(JsonArray list)
{
    while (list.size() > 1 && list[list.size() - 1] == "") list.remove(list.size() - 1);
}

static bool copyReading(JsonArrayConst item, JsonArray out)
{
    const char* unit = item[2] | "";
    if (!validObject(item[0]) || !validPath(item[1])) return false;
    if (strlen(unit) != 1 || !strchr(UNITS, *unit)) return false;
    for (int i = 0; i < 3; i++) out.add(item[i]);
    if (!copyName(item[3], out)) return false;
    dropEmptyEnd(out);
    return true;
}

static bool copySpool(JsonVariantConst item, JsonArray out)
{
    const int automatic = item.is<int>() ? item.as<int>() : item[5] | 0;
    if (automatic < 0 || automatic > MAX_SPOOLS) return false;
    if (item.is<int>()) return automatic && out.add(automatic);
    JsonArray spool = out.add<JsonArray>();
    if (!copyName(item[0], spool)) return false;
    bool empty = spool[0] == "";
    for (int i = 1; i < 5; i++) {
        const char* source = item[i] | "";
        if (!validText(source, 127) || (*source && !strchr(source, '|'))) return false;
        spool.add(source);
        empty &= !*source;
    }
    if (!automatic) {
        dropEmptyEnd(spool);
    } else if (empty) {
        out.remove(out.size() - 1);
        out.add(automatic);
    } else {
        spool.add(automatic);
    }
    return true;
}

// "object" or ["object", name]
static bool copyNamed(JsonVariantConst item, JsonArray out)
{
    JsonVariantConst object = item.is<JsonArrayConst>() ? item[0] : item;
    if (!validObject(object)) return false;
    if (!(item[1] | "")[0]) return out.add(object);
    JsonArray named = out.add<JsonArray>();
    named.add(object);
    return copyName(item[1], named);
}

static bool isMacro(JsonVariantConst item)
{
    return hasType(item.is<JsonArrayConst>() ? item[0] | "" : item | "", "gcode_macro");
}

// A key, a list if it has a name or an icon
static bool copyKey(JsonVariantConst item, JsonArray out)
{
    const int icon = item[2] | 0;
    if (icon < 0 || icon > CHOICE_ICONS) return false;
    const bool macro = isMacro(item);
    if (!macro) {
        const char* key = item.is<JsonArrayConst>() ? item[0] | "" : item | "";
        if (indexOf(KEYS, key) <= 0) return false;
        if (!icon) return out.add(key);
    } else if (!icon) {
        return copyNamed(item, out);
    }
    if (macro && !validObject(item[0])) return false;
    JsonArray copy = out.add<JsonArray>();
    copy.add(item[0]);
    if (!macro) {
        copy.add("");
    } else if (!copyName(item[1], copy)) {
        return false;
    }
    return copy.add(icon);
}

// Limits for everything that is on the pages, the state of the printer has fixed sizes
struct Counts {
    int heads = 0, spools = 0, macros = 0;
    std::vector<std::string> readings;  // as JSON
};

// The same reading often is on several pages, then only its number is stored
static bool copyReadingOnce(JsonVariantConst item, JsonArray out, Counts& all)
{
    if (item.is<int>()) return item.as<int>() > 0 && item.as<int>() <= static_cast<int>(all.readings.size()) && out.add(item);
    if (!copyReading(item, out.add<JsonArray>())) return false;
    std::string text;
    serializeJson(out[out.size() - 1], text);
    const auto at = std::find(all.readings.begin(), all.readings.end(), text);
    if (at == all.readings.end()) {
        all.readings.push_back(text);
        return all.readings.size() <= MAX_VALUES;
    }
    const int number = at - all.readings.begin() + 1;
    out.remove(out.size() - 1);
    return out.add(number);
}

static bool copyField(PageType type, int slot, JsonVariantConst item, JsonArray out, Counts& all)
{
    if (item.isNull() || item == "") return out.add("");
    switch (type) {
        case PageType::Job:
            if (item.is<const char*>()) return indexOf(JOB_ITEMS, item) > 0 && out.add(item);
            return copyReadingOnce(item, out, all);
        case PageType::Heads:
            if (slot < HEAD_SLOTS) return ++all.heads <= MAX_NOZZLES && copyNamed(item, out);
            return copyReadingOnce(item, out, all);
        case PageType::Readings: return copyReadingOnce(item, out, all);
        case PageType::Spools: return ++all.spools <= MAX_SPOOLS && copySpool(item, out);
        case PageType::Keys:
            if (isMacro(item) && ++all.macros > MAX_MACROS) return false;
            return copyKey(item, out);
    }
    return false;
}

bool validChoice(JsonVariantConst in, std::string& out)
{
    JsonDocument doc;
    JsonObject result = doc.to<JsonObject>();
    Counts all;
    if (JsonArrayConst pages = in["p"]; pages.size()) {
        JsonArray list = result["p"].to<JsonArray>();
        for (JsonArrayConst page : pages) {
            const char* type = page[0] | "";
            const char* at   = strlen(type) == 1 ? strchr(PAGE_TYPES, *type) : nullptr;
            if (!at || list.size() >= MAX_PAGES) return false;
            const int kind = at - PAGE_TYPES;
            if (static_cast<int>(page.size()) > PAGE_SLOTS[kind] + 1) return false;
            JsonArray copy = list.add<JsonArray>();
            copy.add(type);
            for (size_t i = 1; i < page.size(); i++) {
                if (!copyField(static_cast<PageType>(kind), i - 1, page[i], copy, all)) return false;
            }
            dropEmptyEnd(copy);
        }
    }
    if (in["l"].is<const char*>()) {
        if (!validText(in["l"], 63)) return false;
        result["l"] = in["l"];
    }
    out.clear();
    if (result.size() == 0) return true;
    serializeJson(doc, out);
    return out.size() <= MAX_CHOICE;
}

// Position from 1, new entries go to the end
template <typename Entry>
static uint8_t placeOf(std::vector<Entry>& list, Entry entry)
{
    const auto at = std::find(list.begin(), list.end(), entry);
    if (at != list.end()) return at - list.begin() + 1;
    list.push_back(std::move(entry));
    return list.size();
}

static PrinterLayout::Named named(JsonVariantConst item)
{
    if (item.is<JsonArrayConst>()) {
        // A key can have an icon but no name
        if (!(item[1] | "")[0]) return named(item[0]);
        return {item[0] | "", item[1] | ""};
    }
    PrinterLayout::Named n{item | "", ""};
    // Only the usual heads are numbered
    if (n.object.compare(0, 8, "extruder")) n.name = readableName(n.object, "temperature");
    return n;
}

void applyChoice(const std::string& choice, PrinterLayout& layout)
{
    JsonDocument doc;
    if (choice.empty() || deserializeJson(doc, choice)) return;
    layout.choice = choice;
    if (doc["l"].is<const char*>()) layout.light = doc["l"].as<const char*>();
    JsonArrayConst pages = doc["p"];
    if (!pages.size()) return;

    const std::vector<PrinterLayout::Reading> known = std::move(layout.readings);
    layout.heads.clear();
    layout.readings.clear();
    layout.guessed = false;
    auto reading   = [&](JsonVariantConst item) -> uint8_t {
        if (item.is<int>()) return item;
        const char* unit = strchr(UNITS, *(item[2] | "n"));
        PrinterLayout::Reading r{item[0] | "", item[1] | "", static_cast<Unit>(unit ? unit - UNITS : 0), item[3] | "", Role::None};
        // The meaning stays, also for the AI assistant
        for (const auto& k : known) {
            if (k.object == r.object && k.path == r.path) r.role = k.role;
        }
        if (r.name.empty() && r.role == Role::None) r.name = readableName(r.object, r.path);
        return placeOf(layout.readings, std::move(r));
    };
    auto spool = [&](JsonVariantConst item) {
        PrinterLayout::Spool s;
        if (item.is<int>()) {
            s.automatic = item;
        } else {
            s = {item[0] | "", item[1] | "", item[2] | "", item[3] | "", item[4] | "", item[5] | 0};
        }
        return placeOf(layout.spools, std::move(s));
    };
    for (JsonArrayConst page : pages) {
        const char* type = strchr(PAGE_TYPES, *(page[0] | "j"));
        PageSpec spec;
        spec.type = static_cast<PageType>(type ? type - PAGE_TYPES : 0);
        for (int i = 0; i < PAGE_SLOTS[static_cast<int>(spec.type)]; i++) {
            JsonVariantConst item = page[i + 1];
            if (item.isNull() || item == "") continue;
            uint8_t& slot = spec.slot[i];
            switch (spec.type) {
                case PageType::Job:
                    slot = item.is<const char*>() ? std::max(0, indexOf(JOB_ITEMS, item)) : FIRST_READING - 1 + reading(item);
                    break;
                case PageType::Heads: slot = i < HEAD_SLOTS ? placeOf(layout.heads, named(item)) : reading(item); break;
                case PageType::Readings: slot = reading(item); break;
                case PageType::Spools: slot = spool(item); break;
                case PageType::Keys:
                    slot = isMacro(item) ? FIRST_MACRO - 1 + placeOf(layout.macros, named(item))
                                         : std::max(0, indexOf(KEYS, item.is<JsonArrayConst>() ? item[0] : item));
                    spec.icon[i] = std::clamp(item[2] | 0, 0, CHOICE_ICONS);
                    break;
            }
        }
        layout.pages.push_back(spec);
    }
    if (std::none_of(layout.spools.begin(), layout.spools.end(), [](const auto& s) { return s.automatic > 0; })) {
        layout.source = SpoolSource::None;
        layout.spoolObjects.clear();
    }
}

void arrangePages(PrinterState& s)
{
    s.pages  = 0;
    auto add = [&](PageType type) -> uint8_t* {
        static uint8_t rest[sizeof(PageSpec::slot)];
        if (s.pages >= MAX_PAGES) return rest;
        s.page[s.pages]      = PageSpec();
        s.page[s.pages].type = type;
        return s.page[s.pages++].slot;
    };
    auto fill = [](uint8_t* slot, int first, int count, int max) {
        for (int i = 0; i < max && first + i < count; i++) slot[i] = first + i + 1;
    };
    fill(add(PageType::Job), 0, JOB_SLOTS, JOB_SLOTS);
    // Up to one row of readings is repeated below all heads. If there are more, they continue on the next pages, and on
    // pages without heads there is room for two rows.
    const bool repeat = s.values <= READING_SLOTS;
    int value         = 0;
    for (int head = 0; head < s.nozzles; head += HEAD_SLOTS) {
        uint8_t* slot   = add(PageType::Heads);
        const int first = repeat || value >= s.values ? 0 : value;
        fill(slot, head, s.nozzles, HEAD_SLOTS);
        fill(slot + HEAD_SLOTS, first, s.values, READING_SLOTS);
        value = std::max(value, std::min(s.values, first + READING_SLOTS));
    }
    for (; value < s.values || s.pages == 1; value += 2 * READING_SLOTS) fill(add(PageType::Readings), value, s.values, 2 * READING_SLOTS);
    for (int spool = 0; spool < s.spools; spool += SPOOL_SLOTS) fill(add(PageType::Spools), spool, s.spools, SPOOL_SLOTS);
    fill(add(PageType::Keys), 0, KEY_SLOTS, KEY_SLOTS);
}

void describeLayout(const PrinterLayout& layout, JsonObject out)
{
    static const char* const SOURCES[] = {"none", "u1", "mmu", "afc", "macros", "spoolman"};
    JsonArray heads = out["h"].to<JsonArray>(), readings = out["v"].to<JsonArray>();
    for (const auto& h : layout.heads) heads.add(h.object);
    for (const auto& r : layout.readings) {
        JsonArray item = readings.add<JsonArray>();
        item.add(r.object);
        item.add(r.path);
        item.add(std::string(1, UNITS[static_cast<int>(r.unit)]));
        item.add(r.name);
        item.add(static_cast<int>(r.role));
    }
    out["source"] = SOURCES[static_cast<int>(layout.source)];
    out["l"]      = layout.light;
}

/* ------------------------------------ Query ------------------------------------ */

std::string statusQuery(const PrinterLayout& layout, std::string (*encode)(const std::string&))
{
    // Every object may only appear once. Without attributes, all of them are delivered.
    std::map<std::string, std::set<std::string>> wanted;
    auto want = [&](const std::string& object, const std::string& path) {
        if (!object.empty()) wanted[object].insert(path.substr(0, path.find('.')));
    };
    want("webhooks", "state");
    for (const char* a : {"state", "filename", "total_duration", "print_duration", "info"}) want("print_stats", a);
    want("display_status", "progress");
    want("virtual_sdcard", "progress");
    want("toolhead", "extruder");
    want("gcode_move", "gcode_position");
    want("motion_report", "live_velocity");
    for (const auto& h : layout.heads) {
        want(h.object, "temperature");
        want(h.object, "target");
    }
    for (const auto& r : layout.readings) {
        want(r.object, r.path);
        if (r.path == "temperature") want(r.object, "target");
    }
    if (!layout.light.empty()) want(layout.light, hasType(layout.light, "output_pin") ? "value" : "color_data");
    switch (layout.source) {
        case SpoolSource::U1:
            for (const char* a : {"filament_vendor", "filament_type", "filament_sub_type", "filament_color_rgba",
                                  "filament_color_multi", "filament_exist"}) {
                want("print_task_config", a);
            }
            break;
        case SpoolSource::HappyHare:
            for (const char* a : {"num_gates", "gate", "filament", "action", "gate_status", "gate_filament_name", "gate_material",
                                  "gate_vendor", "gate_color", "gate_color_rgb", "gate_spool_id", "gate_remaining_weight"}) {
                want("mmu", a);
            }
            break;
        case SpoolSource::Afc:
            for (const auto& o : layout.spoolObjects) {
                for (const char* a : {"prep", "load", "tool_loaded", "material", "color", "filament_name", "spool_vendor",
                                      "spool_id", "weight"}) {
                    want(o, a);
                }
            }
            break;
        case SpoolSource::Macros:
            for (const auto& o : layout.spoolObjects) {
                for (const char* a : {"spool_id", "color", "colour", "active"}) want(o, a);
            }
            break;
        default: break;
    }
    for (const auto& s : layout.spools) {
        for (const auto* source : {&s.type, &s.color, &s.vendor, &s.present}) {
            const size_t bar = source->find('|');
            if (bar != std::string::npos) want(source->substr(0, bar), source->substr(bar + 1));
        }
    }

    std::string query;
    for (const auto& [object, attributes] : wanted) {
        query += (query.empty() ? "/printer/objects/query?" : "&") + encode(object) + "=";
        bool first = true;
        for (const auto& a : attributes) {
            query += (first ? "" : ",") + a;
            first = false;
        }
    }
    if (layout.source == SpoolSource::U1) {
        for (const auto& o : layout.spoolObjects) query += "&" + encode(o);
    }
    return query;
}

JsonVariantConst valueAt(JsonVariantConst object, const std::string& path)
{
    for (size_t start = 0; start <= path.size();) {
        size_t end = path.find('.', start);
        if (end == std::string::npos) end = path.size();
        const std::string part = path.substr(start, end - start);
        object = object.is<JsonArrayConst>() ? object[static_cast<size_t>(atoi(part.c_str()))] : object[part];
        start  = end + 1;
    }
    return object;
}
