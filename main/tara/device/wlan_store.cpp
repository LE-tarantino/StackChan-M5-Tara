// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "wlan_store.h"
#include "core/secrets.h"
#include "leds.h"
#include <ArduinoJson.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mutex>
#include <nvs.h>
#include <optional>

static const char* NAME         = "wifi";
static const char* LEGACY_SPACE = "wifi";
static constexpr int LEGACY_COUNT = 10;

static constexpr size_t MAX_NETWORKS = 10;

using List = std::vector<SavedNetwork>;

static bool save(const List& list)
{
    JsonDocument doc;
    JsonArray all = doc.to<JsonArray>();
    for (const SavedNetwork& item : list) {
        JsonArray one = all.add<JsonArray>();
        one.add(item.ssid);
        one.add(item.password);
    }
    std::string text;
    serializeJson(doc, text);
    if (secrets::save(NAME, text)) return true;
    leds::error();
    return false;
}

// Encrypting needs more stack than the task of Wi-Fi has, so a separate one does that
static std::mutex mutex;  // protects these three
static List networks;
static std::optional<List> pending;
static bool saving = false;

static void saveTask(void*)
{
    while (true) {
        List list;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (!pending) {
                saving = false;
                break;
            }
            list = std::move(*pending);
            pending.reset();
        }
        save(list);
    }
    vTaskDelete(nullptr);
}

static void saveLater()  // with mutex
{
    pending = networks;
    if (saving) return;
    saving = xTaskCreate(saveTask, "wlan-save", 6144, nullptr, 5, nullptr) == pdPASS;
    if (!saving) leds::error();
}

static List load()
{
    List list;
    std::string text;
    JsonDocument doc;
    if (secrets::load(NAME, text) != secrets::Load::Ok || deserializeJson(doc, text)) return list;
    for (JsonArrayConst one : doc.as<JsonArrayConst>()) {
        list.push_back({one[0].as<std::string>(), one[1].as<std::string>()});
    }
    return list;
}

static std::string legacyKey(const char* name, int index)
{
    return index ? name + std::to_string(index) : name;
}

static List loadLegacy()
{
    List list;
    nvs_handle_t nvs;
    if (nvs_open(LEGACY_SPACE, NVS_READONLY, &nvs) != ESP_OK) return list;
    for (int i = 0; i < LEGACY_COUNT; i++) {
        char ssid[33], password[65];
        size_t size = sizeof(ssid);
        if (nvs_get_str(nvs, legacyKey("ssid", i).c_str(), ssid, &size) != ESP_OK) continue;
        size = sizeof(password);
        if (nvs_get_str(nvs, legacyKey("password", i).c_str(), password, &size) != ESP_OK) continue;
        list.push_back({ssid, password});
    }
    nvs_close(nvs);
    return list;
}

void wlanStoreBegin()
{
    std::string text;
    if (secrets::load(NAME, text) == secrets::Load::Missing) {
        const List old = loadLegacy();
        // Only delete open entries once they are stored encrypted
        if (!old.empty() && !save(old)) return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        networks = load();
    }
    std::vector<std::string> names;
    for (int i = 0; i < LEGACY_COUNT; i++) {
        for (const char* name : {"ssid", "password", "channel"}) names.push_back(legacyKey(name, i));
    }
    std::vector<const char*> keys;
    for (const auto& name : names) keys.push_back(name.c_str());
    secrets::wipe(LEGACY_SPACE, keys.data(), keys.size());
    secrets::wipe("nvs.net80211");  // own storage of the Wi-Fi driver from earlier firmware
}

std::vector<SavedNetwork> wlanSaved()
{
    std::lock_guard<std::mutex> lock(mutex);
    return networks;
}

void wlanRemember(const std::string& ssid, const std::string& password)
{
    std::lock_guard<std::mutex> lock(mutex);
    List list = {{ssid, password}};
    for (const SavedNetwork& n : networks) {
        if (n.ssid != ssid && list.size() < MAX_NETWORKS) list.push_back(n);
    }
    if (list == networks) return;
    networks = std::move(list);
    saveLater();
}
