// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Settings in NVS. Every open value has an entry of its own, only what has changed is written. Everything else is
// encrypted: one entry for the AI assistant and one for the system in the area of the system, and one for each of the
// other apps in the area of the apps. Up to 1.23.0 all of them were in the area of the system.
#include "config.h"
#include "camera/picture.h"
#include "core/entity_codec.h"
#include "core/secrets.h"
#include "core/texts.h"
#include "device/leds.h"
#include "home/home_client.h"
#include "home/home_pages.h"
#include "notes/notes.h"
#include "notes/notes_store.h"
#include "printer/moonraker.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <cstring>
#include <esp_log.h>
#include <mutex>
#include <nvs.h>

static const char* TAG       = "tara-config";
static const char* NAMESPACE = "tara";

static std::mutex mutex;       // protects current
static std::mutex writeMutex;  // one change after the other
static Config current;
static bool moveLater = false;  // protected by writeMutex: the settings of the apps are still in the old place

// Brightness and design are stored where the display of the AI assistant and the start screen read them, too
static const char* DISPLAY_NAMESPACE = "display";
static const char* DISPLAY_KEY       = "brightness";
static const char* THEME_KEY         = "theme";

// Entries up to 1.23.0 in the area of the system
static const char* OLD_LAYOUT        = "printer";
static const char* OLD_PAGES         = "home";
static constexpr int OLD_DEVICE_PARTS = 3, OLD_ICON = 100;

static std::string partName(int part)
{
    return "devices" + std::to_string(part);
}

static std::vector<std::string> oldDeviceParts()
{
    std::vector<std::string> found;
    for (int part = 0; part < OLD_DEVICE_PARTS; part++) {
        std::string packed;
        if (secrets::load(partName(part).c_str(), packed) != secrets::Load::Ok) break;
        // If the power failed while saving, a device may be in two parts
        for (auto& id : unpackEntities(packed)) {
            if (std::find(found.begin(), found.end(), id) == found.end()) found.push_back(std::move(id));
        }
    }
    return found;
}

// The icon was multiplied by a smaller number
static std::string oldPages(const std::string& text)
{
    JsonDocument doc;
    if (deserializeJson(doc, text)) return {};
    for (JsonVariant page : doc.as<JsonArray>()) {
        for (JsonVariant tile : page.as<JsonArray>()) {
            JsonVariant value = tile.is<JsonArray>() ? tile[0].as<JsonVariant>() : tile;
            if (value.is<int>()) value.set(value.as<int>() % OLD_ICON + value.as<int>() / OLD_ICON * HOME_ICON);
        }
    }
    std::string out;
    serializeJson(doc, out);
    return out;
}

// Up to 1.2 the devices were stored as [ID, name] among the other settings
static std::vector<std::string> oldDevices(const std::string& text)
{
    std::vector<std::string> devices;
    JsonDocument doc;
    if (deserializeJson(doc, text)) return devices;
    for (JsonArrayConst item : doc.as<JsonArrayConst>()) {
        const std::string id = item[0] | "";
        if (validEntity(id)) devices.push_back(id);
    }
    return devices;
}

/* --------------------------------- Open settings --------------------------------- */

// They are needed before unlocking and reveal nothing about the user
namespace {
template <class Visitor>
void visit(Config& c, Visitor&& v)
{
    v("lang", c.language);
    v("dim", c.dim);
    v("dim_after", c.dimAfter);
    v("off_after", c.offAfter);
    v("ntp", c.ntp);
    v("ai_lang", c.aiLanguage);
    v("wake", c.wakeWord);
    v("wake_level", c.wakeLevel);
    v("idle", c.idleMotion);
    v("base_yaw", c.baseYaw);
    v("base_pitch", c.basePitch);
    v("base_menu", c.baseInMenu);
    v("no_dim", c.noDim);
    v("no_off", c.noOff);
    v("to_base", c.toBase);
}

struct Reader {
    nvs_handle_t nvs;
    template <class V>
    void operator()(const char* key, V& value)
    {
        int32_t n;
        if (nvs_get_i32(nvs, key, &n) == ESP_OK) value = static_cast<V>(n);
    }
};

struct Writer {
    nvs_handle_t nvs;
    const Config &base, &old;
    bool ok = true;
    template <class V>
    void operator()(const char* key, V& value)
    {
        // The same field in the old state is at the same place of the structure
        const auto offset = reinterpret_cast<const char*>(&value) - reinterpret_cast<const char*>(&base);
        const V& before   = *reinterpret_cast<const V*>(reinterpret_cast<const char*>(&old) + offset);
        if (before == value) return;
        if (esp_err_t err = nvs_set_i32(nvs, key, value); err != ESP_OK) {
            ESP_LOGE(TAG, "%s nicht gespeichert: %s", key, esp_err_to_name(err));
            ok = false;
        }
    }
};
}  // namespace

/* ------------------------------- Encrypted settings -------------------------------- */

static std::string text(const JsonDocument& doc)
{
    std::string text;
    serializeJson(doc, text);
    return text;
}

static std::string aiToJson(const Config& c)
{
    JsonDocument doc;
    doc["oa_model"]  = c.openaiModel;
    doc["oa_search"] = c.openaiSearch;
    doc["oa_voice"]  = c.openaiVoice;
    doc["oa_key"]    = c.openaiKey;
    return text(doc);
}

static void aiFromJson(JsonObjectConst doc, Config& c)
{
    c.openaiModel  = doc["oa_model"] | c.openaiModel;
    c.openaiSearch = doc["oa_search"] | c.openaiSearch;
    c.openaiVoice  = doc["oa_voice"] | c.openaiVoice;
    c.openaiKey    = doc["oa_key"] | "";
    validModels(c);
}

// There is hardly any room for separate entries. Only what differs from the default is stored.
static std::string systemToJson(const Config& c)
{
    JsonDocument doc;
    doc.to<JsonObject>();
    const Config usual;
    if (!c.systemSounds) doc["sys"] = false;
    if (c.systemVolume != usual.systemVolume) doc["sysvol"] = c.systemVolume;
    if (c.micLevel != usual.micLevel) doc["mic"] = c.micLevel;
    // Hidden is the usual state of the camera, versions without it would not know that
    if (const int hidden = c.hiddenApps & ~(1 << APP_CAMERA)) doc["hide"] = hidden;
    if (c.visible(APP_CAMERA)) doc["cam"] = true;
    if (c.aiListen != usual.aiListen) doc["listen"] = c.aiListen;
    if (c.micSwitch != usual.micSwitch) doc["mic_by"] = c.micSwitch;
    if (c.timeServers != usual.timeServers) doc["ntp"] = c.timeServers;
    return text(doc);
}

static void systemFromJson(JsonObjectConst doc, Config& c)
{
    const Config usual;
    c.systemSounds = doc["sys"] | true;
    c.systemVolume = doc["sysvol"] | usual.systemVolume;
    c.micLevel     = doc["mic"] | usual.micLevel;
    c.hiddenApps   = ((doc["hide"] | 0) & ~(1 << APP_CAMERA)) | (doc["cam"] | false ? 0 : 1 << APP_CAMERA);
    c.aiListen     = doc["listen"] | usual.aiListen;
    c.micSwitch    = doc["mic_by"] | usual.micSwitch;
    c.timeServers  = doc["ntp"] | usual.timeServers;
    if (!validTimeServers(c.timeServers)) c.timeServers = usual.timeServers;
}

static std::string notesToJson(const Config& c)
{
    JsonDocument doc;
    const Config usual;
    doc["key"] = c.noteKey;
    if (c.noteReceive) doc["recv"] = true;
    if (c.noteMove) doc["move"] = true;
    if (!c.noteTone) doc["tone"] = false;
    if (c.noteBySender) doc["by_sender"] = true;
    if (!c.noteLeds) doc["leds"] = false;
    if (c.noteVolume != usual.noteVolume) doc["vol"] = c.noteVolume;
    if (c.noteOnCard) doc["card"] = true;
    return text(doc);
}

static void notesFromJson(JsonObjectConst doc, Config& c)
{
    const Config usual;
    c.noteKey      = doc["key"] | "";
    c.noteReceive  = doc["recv"] | false;
    c.noteMove     = doc["move"] | false;
    c.noteTone     = doc["tone"] | true;
    c.noteBySender = doc["by_sender"] | false;
    c.noteLeds     = doc["leds"] | true;
    c.noteVolume   = doc["vol"] | usual.noteVolume;
    c.noteOnCard   = doc["card"] | false;
}

static std::string printerToJson(const Config& c)
{
    JsonDocument doc;
    doc["host"] = c.printerHost;
    doc["port"] = c.printerPort;
    doc["key"]  = c.printerKey;
    if (!c.reactions) doc["react"] = false;
    if (!c.printerChoice.empty()) doc["layout"] = c.printerChoice;
    return text(doc);
}

static void printerFromJson(JsonObjectConst doc, Config& c)
{
    c.printerHost   = doc["host"] | "";
    c.printerPort   = doc["port"] | 7125;
    c.printerKey    = doc["key"] | "";
    c.reactions     = doc["react"] | true;
    c.printerChoice = doc["layout"] | "";
}

// The pages refer to the devices by number, so both only change together
static std::string homeToJson(const Config& c)
{
    JsonDocument doc;
    doc["url"]   = c.haUrl;
    doc["token"] = c.haToken;
    JsonArray devices = doc["devices"].to<JsonArray>();
    for (const std::string& id : c.haDevices) devices.add(id);
    if (!c.haPages.empty()) doc["pages"] = c.haPages;
    return text(doc);
}

static void homeFromJson(JsonObjectConst doc, Config& c)
{
    c.haUrl   = doc["url"] | "";
    c.haToken = doc["token"] | "";
    c.haPages = doc["pages"] | "";
    std::vector<std::string> devices;
    for (JsonVariantConst item : doc["devices"].as<JsonArrayConst>()) {
        if (const std::string id = item | ""; validEntity(id)) devices.push_back(id);
    }
    c.haDevices = std::move(devices);
}

static std::string cameraToJson(const Config& c)
{
    JsonDocument doc;
    doc["photo"]  = c.cameraShoot;
    doc["timer"]  = c.cameraTimer;
    doc["delay"]  = c.cameraDelay;
    doc["sound"]  = c.cameraSound;
    doc["effect"] = c.cameraEffect;
    doc["bright"] = c.cameraBrightness;
    return text(doc);
}

static void cameraFromJson(JsonObjectConst doc, Config& c)
{
    const Config usual;
    c.cameraShoot      = doc["photo"] | usual.cameraShoot;
    c.cameraTimer      = doc["timer"] | usual.cameraTimer;
    c.cameraDelay      = doc["delay"] | usual.cameraDelay;
    c.cameraSound      = doc["sound"] | usual.cameraSound;
    c.cameraEffect     = doc["effect"] | usual.cameraEffect;
    c.cameraBrightness = doc["bright"] | usual.cameraBrightness;
}

namespace {
struct Part {
    const char* name;
    secrets::Area area;
    std::string (*write)(const Config&);
    void (*read)(JsonObjectConst, Config&);
};
}  // namespace
static constexpr Part AI = {"config", secrets::Area::System, aiToJson, aiFromJson}, SYSTEM = {"notes", secrets::Area::System, systemToJson, systemFromJson};
static constexpr Part APP_PARTS[] = {{"home", secrets::Area::Apps, homeToJson, homeFromJson},
                                     {"printer", secrets::Area::Apps, printerToJson, printerFromJson},
                                     {"notes", secrets::Area::Apps, notesToJson, notesFromJson},
                                     {"camera", secrets::Area::Apps, cameraToJson, cameraFromJson}};

static secrets::Load loadPart(const Part& part, JsonDocument& doc)
{
    std::string text;
    const auto result = secrets::load(part.name, text, part.area);
    if (result == secrets::Load::Ok && deserializeJson(doc, text)) return secrets::Load::Unreadable;
    return result;
}

static bool savePart(const Part& part, const Config& c)
{
    return secrets::save(part.name, part.write(c), part.area);
}

/* ----------------------------- Data of older versions ------------------------------ */

// What version 1.0 stored openly. Its access keys were bound to the chip and cannot be taken over.
static bool readLegacy(Config& c)
{
    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return false;
    bool found = false;
    auto text  = [&](const char* key, std::string& value) {
        size_t size = 0;
        if (nvs_get_str(nvs, key, nullptr, &size) != ESP_OK || size == 0) return;
        std::string t(size, '\0');
        if (nvs_get_str(nvs, key, t.data(), &size) != ESP_OK) return;
        value = t.c_str();
        found = true;
    };
    std::string devices;
    text("pr_host", c.printerHost);
    text("ha_url", c.haUrl);
    text("oa_model", c.openaiModel);
    validModels(c);
    text("oa_voice", c.openaiVoice);
    text("ha_devices", devices);
    if (!devices.empty()) c.haDevices = oldDevices(devices);
    Reader{nvs}("pr_port", c.printerPort);
    nvs_close(nvs);
    return found;
}

static void wipeLegacy()
{
    static const char* const KEYS[] = {"pr_host",  "pr_port",  "pr_key", "ha_url",    "ha_token",
                                       "oa_model", "oa_voice", "oa_key", "ha_devices", "note_poll",
                                       "note_recv", "note_move", "reactions"};
    secrets::wipe(NAMESPACE, KEYS, std::size(KEYS));
    // "eigen": predecessor of this firmware. mqtt and websocket: access of the factory firmware to the XiaoZhi
    // service, it fetches a new one when needed.
    for (const char* space : {"eigen", "mqtt", "websocket"}) secrets::wipe(space);
}

// Settings of the apps that an older version stored in the area of the system. They count more than what is already in
// the area of the apps: either moving them was interrupted, then both are the same, or the older version was in use
// again meanwhile. ai and system: the entries there. Returns whether there is anything to move.
static bool readOldApps(JsonObjectConst ai, JsonObjectConst system, Config& c)
{
    bool found = false;
    auto take  = [&found](JsonVariantConst value, std::string& to) {
        if (!value.is<const char*>()) return;
        found = true;
        if (*value.as<const char*>()) to = value.as<const char*>();
    };
    if (*(ai["pr_host"] | "")) {
        c.printerPort = ai["pr_port"] | 7125;
        c.printerKey.clear();
    }
    take(ai["pr_host"], c.printerHost);
    take(ai["pr_key"], c.printerKey);
    if (*(ai["ha_url"] | "")) c.haToken.clear();
    take(ai["ha_url"], c.haUrl);
    take(ai["ha_token"], c.haToken);
    std::string text;
    if (secrets::stored(OLD_LAYOUT)) {
        found = true;
        if (secrets::load(OLD_LAYOUT, text) == secrets::Load::Ok) c.printerChoice = text;
    }

    std::vector<std::string> devices = oldDeviceParts();
    for (int part = 0; part < OLD_DEVICE_PARTS; part++) found |= secrets::stored(partName(part).c_str());
    if (ai["ha_devices"].is<const char*>()) {
        found = true;
        if (devices.empty()) devices = oldDevices(ai["ha_devices"]);
    }
    if (secrets::stored(OLD_PAGES)) {
        found = true;
        if (secrets::load(OLD_PAGES, text) == secrets::Load::Ok) c.haPages = oldPages(text);
    } else if (!devices.empty()) {
        c.haPages.clear();  // they belonged to other devices
    }
    if (!devices.empty()) c.haDevices = std::move(devices);

    if (system["key"].is<const char*>()) {
        found = true;
        if (*(system["key"] | "")) {
            const bool onCard = c.noteOnCard;
            notesFromJson(system, c);
            c.noteOnCard = onCard;
        }
    }
    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        for (const auto& [key, value] : {std::pair{"note_recv", &c.noteReceive}, std::pair{"note_move", &c.noteMove}, std::pair{"reactions", &c.reactions}}) {
            int32_t n;
            if (nvs_get_i32(nvs, key, &n) != ESP_OK) continue;
            *value = n;
            found  = true;
        }
        nvs_close(nvs);
    }
    return found;
}

// First everything is copied and read again, only then the old entries are deleted. After an interruption it starts over.
static bool moveApps(const Config& c)
{
    for (const Part& part : APP_PARTS) {
        std::string copy;
        if (!savePart(part, c) || secrets::load(part.name, copy, part.area) != secrets::Load::Ok || copy != part.write(c)) return false;
    }
    bool ok = secrets::erase(OLD_LAYOUT);
    // The first part first: without it the others do not count any more. Then the pages.
    for (int part = 0; part < OLD_DEVICE_PARTS; part++) ok = ok && secrets::erase(partName(part).c_str());
    ok = ok && secrets::erase(OLD_PAGES) && savePart(AI, c) && savePart(SYSTEM, c);
    if (ok) wipeLegacy();
    return ok;
}

static void clampValues(Config& c)
{
    c.language    = std::clamp(c.language, 0, LANGUAGE_COUNT - 1);
    c.bright      = std::clamp(c.bright, BRIGHT_MIN, 100);
    c.dim         = std::clamp(c.dim, BRIGHT_MIN, 100);
    c.dimAfter    = validWait(DIM_STEPS, c.dimAfter);
    c.offAfter    = validWait(OFF_STEPS, c.offAfter);
    c.printerPort = std::clamp(c.printerPort, 1, 65535);
    c.aiLanguage  = std::clamp(c.aiLanguage, -1, LANGUAGE_COUNT - 1);
    c.wakeWord    = std::clamp(c.wakeWord, 0, WAKE_COUNT - 1);
    c.wakeLevel   = std::clamp(c.wakeLevel, 0, WAKE_LEVELS - 1);
    c.micLevel    = std::clamp(c.micLevel, 0, MIC_LEVELS - 1);
    c.hiddenApps &= (1 << APP_COUNT) - 1;
    c.noteVolume   = std::clamp(c.noteVolume, VOLUME_MIN, 100);
    c.systemVolume = std::clamp(c.systemVolume, VOLUME_MIN, 100);
    c.micSwitch   = std::clamp(c.micSwitch, 0, MIC_SWITCHES - 1);
    c.cameraShoot  = std::clamp(c.cameraShoot, 0, SHOOT_CHOICES - 1);
    c.cameraTimer  = c.cameraShoot == SHOOT_BY_DISPLAY ? TIMER_BY_STROKE : std::clamp(c.cameraTimer, 0, TIMER_CHOICES - 1);
    c.cameraDelay  = std::clamp(c.cameraDelay, CAMERA_DELAY_MIN, CAMERA_DELAY_MAX);
    c.cameraEffect = std::clamp(c.cameraEffect, 0, EFFECT_COUNT - 1);
    c.cameraBrightness = std::clamp(c.cameraBrightness, -CAMERA_BRIGHTNESS, CAMERA_BRIGHTNESS);
    c.aiListen    = std::clamp(c.aiListen, LISTEN_MIN, LISTEN_MAX);
    c.idleMotion  = std::clamp(c.idleMotion, 0, IDLE_LEVELS - 1);
    for (int* apps : {&c.noDim, &c.noOff, &c.toBase}) *apps &= (1 << APP_COUNT) - 1;
    c.baseYaw     = std::clamp(c.baseYaw, -HEAD_YAW_MAX, HEAD_YAW_MAX);
    c.basePitch   = std::clamp(c.basePitch, HEAD_PITCH_MIN, HEAD_PITCH_MAX);
    if (c.haDevices.size() > HA_MAX_DEVICES) {
        c.haDevices = std::vector<std::string>(c.haDevices.begin(), c.haDevices.begin() + HA_MAX_DEVICES);
    }
}

void configLoad()
{
    Config c;
    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        // Up to 1.19.0 the assistant had times of its own. Whoever had set one wants it to dim.
        int dim = WAIT_NEVER, off = WAIT_NEVER;
        Reader{nvs}("ai_dim", dim);
        Reader{nvs}("ai_off", off);
        if (validWait(DIM_STEPS, dim) != WAIT_NEVER) c.noDim = 0;
        if (validWait(OFF_STEPS, off) != WAIT_NEVER) c.noOff = 0;
        visit(c, Reader{nvs});
        nvs_close(nvs);
    }
    if (nvs_open(DISPLAY_NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        Reader{nvs}(DISPLAY_KEY, c.bright);
        char theme[8];
        size_t size = sizeof(theme);
        if (nvs_get_str(nvs, THEME_KEY, theme, &size) == ESP_OK) c.dark = strcmp(theme, "light") != 0;
        nvs_close(nvs);
    }
    if (secrets::state() == secrets::State::Open) {
        JsonDocument ai, system;
        const bool first = loadPart(AI, ai) == secrets::Load::Missing;
        loadPart(SYSTEM, system);
        aiFromJson(ai.as<JsonObjectConst>(), c);
        systemFromJson(system.as<JsonObjectConst>(), c);
        for (const Part& part : APP_PARTS) {
            JsonDocument doc;
            if (loadPart(part, doc) == secrets::Load::Ok) part.read(doc.as<JsonObjectConst>(), c);
        }
        moveLater = first && readLegacy(c);
        moveLater |= readOldApps(ai.as<JsonObjectConst>(), system.as<JsonObjectConst>(), c);
        clampValues(c);
        if (moveLater) {
            moveLater = !moveApps(c);
            if (moveLater) leds::error();
        } else {
            wipeLegacy();
        }
    }
    clampValues(c);
    notesUseCard(c.noteOnCard);
    std::lock_guard<std::mutex> lock(mutex);
    current = c;
}

Config configGet()
{
    std::lock_guard<std::mutex> lock(mutex);
    return current;
}

bool configUpdate(const std::function<void(Config&)>& change)
{
    std::lock_guard<std::mutex> writing(writeMutex);
    Config before = configGet();
    Config after  = before;
    change(after);
    clampValues(after);

    // Otherwise the old entries would win at the next start
    if (moveLater && secrets::state() == secrets::State::Open) moveLater = !moveApps(before);
    bool ok = true;
    // Never store it unencrypted, rather not at all
    auto store = [&](const Part& part, bool possible) {
        const std::string old = part.write(before);
        if (part.write(after) == old || (possible && savePart(part, after))) return;
        JsonDocument doc;
        deserializeJson(doc, old);
        part.read(doc.as<JsonObjectConst>(), after);
        ok = false;
    };
    store(AI, true);
    store(SYSTEM, true);
    for (const Part& part : APP_PARTS) store(part, !moveLater);
    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        Writer write{.nvs = nvs, .base = after, .old = before};
        visit(after, write);
        ok = write.ok && nvs_commit(nvs) == ESP_OK && ok;
        nvs_close(nvs);
    } else {
        ok = false;
    }
    if ((before.bright != after.bright || before.dark != after.dark) &&
        nvs_open(DISPLAY_NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        ok = nvs_set_i32(nvs, DISPLAY_KEY, after.bright) == ESP_OK &&
             nvs_set_str(nvs, THEME_KEY, after.dark ? "dark" : "light") == ESP_OK && nvs_commit(nvs) == ESP_OK && ok;
        nvs_close(nvs);
    }
    if (!ok) leds::error();
    {
        std::lock_guard<std::mutex> lock(mutex);
        current = after;
    }

    if (before.printerHost != after.printerHost || before.printerPort != after.printerPort ||
        before.printerKey != after.printerKey || before.printerChoice != after.printerChoice) {
        moonrakerReconfigure();
    }
    if (before.haUrl != after.haUrl || before.haToken != after.haToken || !(before.haDevices == after.haDevices) ||
        before.haPages != after.haPages) {
        homeReconfigure();
    }
    if (before.noteOnCard != after.noteOnCard) {
        if (!after.noteOnCard) notesStoreFlush();  // they stay on the card
        notesUseCard(after.noteOnCard);
    }
    return ok;
}
