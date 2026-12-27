// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Settings in NVS. Every open value has an entry of its own, only what has changed is written. Access keys, addresses
// and devices share one encrypted entry.
#include "config.h"
#include "core/entity_codec.h"
#include "core/secrets.h"
#include "core/texts.h"
#include "device/leds.h"
#include "home/home_client.h"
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

// Brightness and design are stored where the display of the AI assistant and the start screen read them, too
static const char* DISPLAY_NAMESPACE = "display";
static const char* DISPLAY_KEY       = "brightness";
static const char* THEME_KEY         = "theme";
static const char* SAFE_NAME         = "config";  // in the encrypted storage

static const char* NOTES_NAME        = "notes";
static const char* CHOICE_NAME       = "printer";
static const char* PAGES_NAME        = "home";

static bool devicesStored            = false;  // protected by writeMutex

// The devices are spread over several entries. When changing an entry, NVS needs room for its old and its new version,
// which would be too much for the whole list at once.
static constexpr size_t DEVICES_PER_PART = 24;
static constexpr size_t DEVICE_PARTS     = (HA_MAX_DEVICES + DEVICES_PER_PART - 1) / DEVICES_PER_PART;

static std::string partName(size_t part)
{
    return "devices" + std::to_string(part);
}

static secrets::Load loadDevices(std::vector<std::string>& devices)
{
    std::vector<std::string> found;
    for (size_t part = 0; part < DEVICE_PARTS; part++) {
        std::string packed;
        const auto result = secrets::load(partName(part).c_str(), packed);
        if (result == secrets::Load::Missing && part > 0) break;
        if (result != secrets::Load::Ok) return result;
        // If the power failed while saving, a device may be in two parts
        for (auto& id : unpackEntities(packed)) {
            if (std::find(found.begin(), found.end(), id) == found.end()) found.push_back(std::move(id));
        }
    }
    devices = std::move(found);
    return secrets::Load::Ok;
}

static bool saveDevices(const std::vector<std::string>& devices)
{
    for (size_t part = 0; part < DEVICE_PARTS; part++) {
        const size_t from = std::min(devices.size(), part * DEVICES_PER_PART), to = std::min(devices.size(), from + DEVICES_PER_PART);
        const std::string packed = packEntities({devices.begin() + from, devices.begin() + to});
        std::string stored;
        const auto result = secrets::load(partName(part).c_str(), stored);
        if (result == secrets::Load::Ok ? stored == packed : result == secrets::Load::Missing && part > 0 && from == to) continue;
        if (!secrets::save(partName(part).c_str(), packed)) return false;
    }
    return true;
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
    v("reactions", c.reactions);
    v("ai_lang", c.aiLanguage);
    v("wake", c.wakeWord);
    v("wake_level", c.wakeLevel);
    v("idle", c.idleMotion);
    v("note_recv", c.noteReceive);
    v("note_move", c.noteMove);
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

static std::string safeToJson(const Config& c)
{
    JsonDocument doc;
    doc["pr_host"]    = c.printerHost;
    doc["pr_port"]    = c.printerPort;
    doc["pr_key"]     = c.printerKey;
    doc["ha_url"]     = c.haUrl;
    doc["ha_token"]   = c.haToken;
    doc["oa_model"]   = c.openaiModel;
    doc["oa_search"]  = c.openaiSearch;
    doc["oa_voice"]   = c.openaiVoice;
    doc["oa_key"]     = c.openaiKey;
    std::string text;
    serializeJson(doc, text);
    return text;
}

static bool safeFromJson(const std::string& text, Config& c)
{
    JsonDocument doc;
    if (deserializeJson(doc, text)) return false;
    c.printerHost = doc["pr_host"] | "";
    c.printerPort = doc["pr_port"] | 7125;
    c.printerKey  = doc["pr_key"] | "";
    c.haUrl       = doc["ha_url"] | "";
    c.haToken     = doc["ha_token"] | "";
    if (doc["ha_devices"].is<const char*>()) c.haDevices = oldDevices(doc["ha_devices"]);
    c.openaiModel = doc["oa_model"] | c.openaiModel;
    c.openaiSearch = doc["oa_search"] | c.openaiSearch;
    c.openaiVoice = doc["oa_voice"] | c.openaiVoice;
    c.openaiKey   = doc["oa_key"] | "";
    validModels(c);
    return true;
}

// The messages have an entry of their own, so that less free memory is needed for a change. The tones, hidden apps and
// the listening time are in there, too, as there is hardly any room left for separate entries. Only what differs from
// the default is stored.
static std::string notesToJson(const Config& c)
{
    JsonDocument doc;
    doc["key"] = c.noteKey;
    const Config usual;
    if (!c.noteTone) doc["tone"] = false;
    if (c.noteBySender) doc["by_sender"] = true;
    if (!c.noteLeds) doc["leds"] = false;
    if (c.noteVolume != usual.noteVolume) doc["vol"] = c.noteVolume;
    if (!c.systemSounds) doc["sys"] = false;
    if (c.systemVolume != usual.systemVolume) doc["sysvol"] = c.systemVolume;
    if (c.micLevel != usual.micLevel) doc["mic"] = c.micLevel;
    if (c.hiddenApps) doc["hide"] = c.hiddenApps;
    if (c.aiListen != usual.aiListen) doc["listen"] = c.aiListen;
    if (c.micSwitch != usual.micSwitch) doc["mic_by"] = c.micSwitch;
    if (c.timeServers != usual.timeServers) doc["ntp"] = c.timeServers;
    std::string text;
    serializeJson(doc, text);
    return text;
}

static void notesFromJson(const std::string& text, Config& c)
{
    JsonDocument doc;
    if (deserializeJson(doc, text)) return;
    c.noteKey  = doc["key"] | "";
    c.noteTone = doc["tone"] | true;
    c.noteBySender = doc["by_sender"] | false;
    c.noteLeds = doc["leds"] | true;
    const Config usual;
    c.noteVolume   = doc["vol"] | usual.noteVolume;
    c.systemSounds = doc["sys"] | true;
    c.systemVolume = doc["sysvol"] | usual.systemVolume;
    c.micLevel     = doc["mic"] | usual.micLevel;
    c.hiddenApps   = doc["hide"] | 0;
    c.aiListen     = doc["listen"] | usual.aiListen;
    c.micSwitch    = doc["mic_by"] | usual.micSwitch;
    c.timeServers  = doc["ntp"] | usual.timeServers;
    if (!validTimeServers(c.timeServers)) c.timeServers = usual.timeServers;
}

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
                                       "oa_model", "oa_voice", "oa_key", "ha_devices", "note_poll"};
    secrets::wipe(NAMESPACE, KEYS, std::size(KEYS));
    // "eigen": predecessor of this firmware. mqtt and websocket: access of the factory firmware to the XiaoZhi
    // service, it fetches a new one when needed.
    for (const char* space : {"eigen", "mqtt", "websocket"}) secrets::wipe(space);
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
    c.aiListen    = std::clamp(c.aiListen, LISTEN_MIN, LISTEN_MAX);
    c.idleMotion  = std::clamp(c.idleMotion, 0, IDLE_LEVELS - 1);
    for (int* apps : {&c.noDim, &c.noOff, &c.toBase}) *apps &= (1 << APP_COUNT) - 1;
    c.baseYaw     = std::clamp(c.baseYaw, -HEAD_YAW_MAX, HEAD_YAW_MAX);
    c.basePitch   = std::clamp(c.basePitch, HEAD_PITCH_MIN, HEAD_PITCH_MAX);
    if (c.haDevices.size() > HA_MAX_DEVICES) c.haDevices.resize(HA_MAX_DEVICES);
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
        std::string text;
        const auto found = secrets::load(SAFE_NAME, text);
        bool stored      = found != secrets::Load::Missing;
        if (found == secrets::Load::Ok) safeFromJson(text, c);
        if (!stored) {
            // Only delete open values once they are stored encrypted
            stored = !readLegacy(c) || (clampValues(c), secrets::save(SAFE_NAME, safeToJson(c)));
        }
        if (secrets::load(NOTES_NAME, text) == secrets::Load::Ok) notesFromJson(text, c);
        if (secrets::load(CHOICE_NAME, text) == secrets::Load::Ok) c.printerChoice = text;
        if (secrets::load(PAGES_NAME, text) == secrets::Load::Ok) c.haPages = text;
        const auto devices = loadDevices(c.haDevices);
        devicesStored = devices != secrets::Load::Missing || c.haDevices.empty();
        if (!devicesStored) {
            // Taken over from an older version, then removed there
            devicesStored = saveDevices(c.haDevices);
            stored        = stored && devicesStored && secrets::save(SAFE_NAME, safeToJson(c));
        }
        if (stored) {
            wipeLegacy();
        } else {
            leds::error();
        }
    }
    clampValues(c);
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

    bool ok = true;
    if (before.haDevices != after.haDevices || !devicesStored) {
        ok            = saveDevices(after.haDevices);
        devicesStored = ok;
        if (!ok) {
            // Take back the parts already written
            after.haDevices = before.haDevices;
            devicesStored   = saveDevices(before.haDevices);
        }
    }
    // The pages refer to the devices by number, so they only change together
    if (!ok) {
        after.haPages = before.haPages;
    } else if (before.haPages != after.haPages && !secrets::save(PAGES_NAME, after.haPages)) {
        after.haPages   = before.haPages;
        after.haDevices = before.haDevices;
        devicesStored   = saveDevices(before.haDevices);
        ok              = false;
    }
    // Never store it unencrypted, rather not at all
    if (const std::string text = safeToJson(after); text != safeToJson(before) && (!ok || !secrets::save(SAFE_NAME, text))) {
        safeFromJson(safeToJson(before), after);
        ok = false;
    }
    // Never written as long as the recognition is enough
    if (before.printerChoice != after.printerChoice && !secrets::save(CHOICE_NAME, after.printerChoice)) {
        after.printerChoice = before.printerChoice;
        ok                  = false;
    }
    if (const std::string text = notesToJson(after); text != notesToJson(before) && !secrets::save(NOTES_NAME, text)) {
        notesFromJson(notesToJson(before), after);
        after.noteReceive = before.noteReceive;
        ok                = false;
    }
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
    if (before.haUrl != after.haUrl || before.haToken != after.haToken || before.haDevices != after.haDevices ||
        before.haPages != after.haPages) {
        homeReconfigure();
    }
    return ok;
}
