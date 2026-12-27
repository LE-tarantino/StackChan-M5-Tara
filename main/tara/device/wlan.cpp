// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Wi-Fi in the menu and in the AI assistant
#include "core/config.h"
#include "core/sys.h"
#include "core/texts.h"
#include "device.h"
#include "leds.h"
#include <atomic>
#include <algorithm>
#include <cstring>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>
#include <hal/hal.h>
#include <mutex>
#include <ping/ping_sock.h>
#include "wlan_store.h"

static const char* TAG = "tara-wlan";

static constexpr int GOT_IP = BIT0, LOST = BIT1, REQUEST = BIT2, SCAN = BIT3;
static constexpr int CONNECT_TIMEOUT = 20000;

static std::mutex mutex;  // protects everything below
static sys::WifiState state = sys::WifiState::Off;
static std::string ssid, ip, error;
static std::vector<sys::WifiNet> networks;
static unsigned networksGeneration = 0;
static bool scanning               = false;
static std::string wantedSsid, wantedPassword;
static bool wantedSave = false;

static std::vector<wifi_ap_record_t> accessPoints;  // of the last scan, strongest first, belongs to the task

static EventGroupHandle_t events;
static int lostReason = 0;
static std::function<void(bool)> changed;

static void setState(sys::WifiState s, const std::string& name)
{
    std::lock_guard<std::mutex> lock(mutex);
    state = s;
    ssid  = name;
}

static void onEvent(void*, esp_event_base_t base, int32_t id, void* data)
{
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        char text[16];
        esp_ip4addr_ntoa(&static_cast<ip_event_got_ip_t*>(data)->ip_info.ip, text, sizeof(text));
        {
            std::lock_guard<std::mutex> lock(mutex);
            ip = text;
        }
        xEventGroupSetBits(events, GOT_IP);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        lostReason = static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
        xEventGroupClearBits(events, GOT_IP);
        xEventGroupSetBits(events, LOST);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        xEventGroupClearBits(events, GOT_IP);
        xEventGroupSetBits(events, LOST);
    }
}

// Blocks for about two seconds
static void scan()
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        scanning = true;
    }
    std::vector<sys::WifiNet> found;
    bool ok = esp_wifi_scan_start(nullptr, true) == ESP_OK;
    if (ok) {
        uint16_t count = 0;
        esp_wifi_scan_get_ap_num(&count);
        count = std::min<uint16_t>(count, 40);
        std::vector<wifi_ap_record_t> records(count);
        ok = esp_wifi_scan_get_ap_records(&count, records.data()) == ESP_OK;
        for (int i = 0; ok && i < count; i++) {
            const auto& r = records[i];
            std::string name(reinterpret_cast<const char*>(r.ssid), strnlen(reinterpret_cast<const char*>(r.ssid), 32));
            if (name.empty()) continue;
            auto same = std::find_if(found.begin(), found.end(), [&](const auto& n) { return n.ssid == name; });
            if (same == found.end()) {
                found.push_back({name, r.rssi, r.authmode == WIFI_AUTH_OPEN});
            } else {
                same->rssi = std::max<int>(same->rssi, r.rssi);
            }
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
        std::sort(records.begin(), records.end(), [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
        accessPoints = std::move(records);
    }
    std::lock_guard<std::mutex> lock(mutex);
    scanning = false;
    if (ok) {
        networks = std::move(found);
        networksGeneration++;
    }
}

static bool isAuthError(int reason)
{
    switch (reason) {
        case WIFI_REASON_AUTH_EXPIRE:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_MIC_FAILURE: return true;
        default: return false;
    }
}

static int8_t fullPower = 0;  // before the first reduction
static bool reduced     = false;

static void setReduced(bool on)
{
    static constexpr int8_t REDUCED = 52;  // 13 dBm in steps of 0.25
    static std::mutex once;
    std::lock_guard<std::mutex> lock(once);
    if (on == reduced || (fullPower == 0 && esp_wifi_get_max_tx_power(&fullPower) != ESP_OK)) return;
    const esp_err_t err = esp_wifi_set_max_tx_power(on ? std::min(REDUCED, fullPower) : fullPower);
    if (err == ESP_OK) reduced = on;
    ESP_LOGI(TAG, "%s Sendeleistung: %s", on ? "Verringerte" : "Volle", esp_err_to_name(err));
}

// Returns true as soon as there is an address. Stops if another network was chosen in the menu.
static bool connectTo(const std::string& name, const std::string& password)
{
    wifi_config_t config = {};
    memcpy(config.sta.ssid, name.data(), std::min(name.size(), sizeof(config.sta.ssid)));
    memcpy(config.sta.password, password.data(), std::min(password.size(), sizeof(config.sta.password)));
    config.sta.scan_method        = WIFI_ALL_CHANNEL_SCAN;
    config.sta.sort_method        = WIFI_CONNECT_AP_BY_SIGNAL;
    config.sta.sae_pwe_h2e        = WPA3_SAE_PWE_BOTH;
    config.sta.pmf_cfg.capable    = true;
    config.sta.threshold.authmode = password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA_PSK;
    // The scan just now has already found the best access point, searching all channels again would take over two seconds
    const auto best = std::find_if(accessPoints.begin(), accessPoints.end(), [&](const auto& r) {
        return name == std::string(reinterpret_cast<const char*>(r.ssid), strnlen(reinterpret_cast<const char*>(r.ssid), 32));
    });
    if (best != accessPoints.end()) {
        config.sta.channel   = best->primary;
        config.sta.bssid_set = true;
        memcpy(config.sta.bssid, best->bssid, sizeof(config.sta.bssid));
        config.sta.scan_method = WIFI_FAST_SCAN;
    }

    setState(sys::WifiState::Connecting, name);
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(100));
    if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK) return false;

    const TickType_t start = xTaskGetTickCount();
    int authErrors         = 0;
    lostReason             = 0;
    while (true) {
        const int elapsed = pdTICKS_TO_MS(xTaskGetTickCount() - start);
        if (elapsed >= CONNECT_TIMEOUT) return false;
        xEventGroupClearBits(events, GOT_IP | LOST);
        if (esp_wifi_connect() != ESP_OK) return false;
        const int bits = xEventGroupWaitBits(events, GOT_IP | LOST | REQUEST, pdFALSE, pdFALSE,
                                             pdMS_TO_TICKS(CONNECT_TIMEOUT - elapsed));
        if (bits & REQUEST) return false;
        if (bits & GOT_IP) {
            setState(sys::WifiState::Connected, name);
            ESP_LOGI(TAG, "verbunden, Empfang %d dBm", sys::wifiRssi());
            return true;
        }
        if (!(bits & LOST)) return false;
        ESP_LOGW(TAG, "getrennt, Grund %d", lostReason);
        if (config.sta.bssid_set) {  // perhaps another access point will do
            config.sta.bssid_set   = false;
            config.sta.channel     = 0;
            config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
            esp_wifi_set_config(WIFI_IF_STA, &config);
        }
        // Received well, but no answer: either the router does not understand us or the supply cannot deliver the peaks
        if (best != accessPoints.end() && best->rssi >= -60) setReduced(!reduced);
        if (isAuthError(lostReason) && ++authErrors >= 3) return false;
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

static std::string passwordFor(const std::string& name)
{
    for (const auto& item : wlanSaved()) {
        if (item.ssid == name) return item.password;
    }
    return "";
}

// A network chosen in the menu. It is only saved once the connection is up.
static bool handleRequest()
{
    std::string name, password;
    bool save;
    {
        std::lock_guard<std::mutex> lock(mutex);
        name     = wantedSsid;
        password = wantedPassword;
        save     = wantedSave;
        wantedPassword.clear();
        // Deleted together with the values, otherwise a newer choice would get lost
        xEventGroupClearBits(events, REQUEST);
    }
    if (name.empty()) return false;
    if (!save) password = passwordFor(name);
    if (connectTo(name, password)) {
        wlanRemember(name, password);
        return true;
    }
    if (xEventGroupGetBits(events) & REQUEST) return handleRequest();
    {
        std::lock_guard<std::mutex> lock(mutex);
        state = sys::WifiState::Failed;
        error = isAuthError(lostReason) ? tr(T::wrongPassword) : "";
    }
    leds::error();
    esp_wifi_disconnect();
    // Leave the error on display before going on with the known networks
    xEventGroupWaitBits(events, REQUEST | SCAN, pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
    return false;
}

static bool connectSaved()
{
    const auto saved = wlanSaved();
    if (saved.empty()) {
        setState(sys::WifiState::Off, "");
        return false;
    }
    setState(sys::WifiState::Connecting, saved.front().ssid);
    scan();
    std::vector<sys::WifiNet> found;
    {
        std::lock_guard<std::mutex> lock(mutex);
        found = networks;
    }
    auto visible = [&](const std::string& name) {
        return std::any_of(found.begin(), found.end(), [&](const auto& n) { return n.ssid == name; });
    };
    // First the visible ones in the order of the last choice, then the preferred one in case it is hidden
    for (const auto& item : saved) {
        if (!visible(item.ssid)) continue;
        if (connectTo(item.ssid, item.password)) return true;
        if (xEventGroupGetBits(events) & REQUEST) return false;
    }
    if (!visible(saved.front().ssid) && connectTo(saved.front().ssid, saved.front().password)) return true;
    return false;
}

// After a dropout the same network is usually there again right away, searching first would take two seconds more
static bool reconnect()
{
    const std::string name = sys::wifiSsid();
    return !name.empty() && connectTo(name, passwordFor(name));
}

static void wlanTask(void*)
{
    int wait = 5000;
    while (true) {
        const int bits = xEventGroupGetBits(events);
        bool connected = bits & GOT_IP;
        if (bits & REQUEST) {
            connected = handleRequest();
        } else if (bits & SCAN) {
            xEventGroupClearBits(events, SCAN);
            scan();
            continue;
        } else if (!connected) {
            connected = connectSaved();
        }
        if (connected) {
            wait = 5000;
            if (const Config c = configGet(); c.ntp) GetHAL().startSntp(c.timeServers);
            xEventGroupClearBits(events, LOST);
            // The connection may be gone again between address and deletion
            if (!(xEventGroupGetBits(events) & GOT_IP)) continue;
            if (changed) changed(true);
            // Searching interrupts the reception only for moments
            while (xEventGroupWaitBits(events, LOST | REQUEST | SCAN, pdFALSE, pdFALSE, portMAX_DELAY) == (GOT_IP | SCAN)) {
                xEventGroupClearBits(events, SCAN);
                scan();
            }
            if (changed) changed(false);
            if (!(xEventGroupGetBits(events) & REQUEST)) {
                ESP_LOGW(TAG, "Verbindung verloren, Grund %d", lostReason);
                reconnect();
            }
            continue;
        }
        if (xEventGroupGetBits(events) & REQUEST) continue;
        if (wait == 5000 && wlanHasSavedNetwork()) leds::error();  // only at the first attempt in vain
        if (!wlanHasSavedNetwork()) {
            xEventGroupWaitBits(events, REQUEST | SCAN, pdFALSE, pdFALSE, portMAX_DELAY);
        } else {
            xEventGroupWaitBits(events, REQUEST | SCAN, pdFALSE, pdFALSE, pdMS_TO_TICKS(wait));
            wait = std::min(wait * 2, 60000);
        }
    }
}

bool wlanHasSavedNetwork()
{
    return !wlanSaved().empty();
}

void wlanSaveEnergy(bool on)
{
    if (events) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_ps(on ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE));
}

void wlanBegin(std::function<void(bool)> onChange)
{
    events    = xEventGroupCreate();
    changed   = std::move(onChange);
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(err);
    esp_netif_t* netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(netif, "stackchan");
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable         = false;
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onEvent, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, onEvent, nullptr));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    xTaskCreate(wlanTask, "wlan", 5120, nullptr, 4, nullptr);
}

namespace sys {

int wifiRssi()
{
    if (!events || !(xEventGroupGetBits(events) & GOT_IP)) return 0;
    wifi_ap_record_t ap;
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

static std::atomic<bool> keepFull{false};  // sending stalled, no more reduction until the restart

void wifiFitTransmit()
{
    const int rssi = wifiRssi();
    if (keepFull || rssi == 0) return;
    if (rssi >= -60) setReduced(true);
    if (rssi < -66) setReduced(false);
}

void wifiFullTransmit()
{
    keepFull = true;
    setReduced(false);
}

// Runs in the task of the ping session, which ends itself by deleting it
static void onProbed(esp_ping_handle_t session, void*)
{
    uint32_t asked = 0, answered = 0;
    esp_ping_get_profile(session, ESP_PING_PROF_REQUEST, &asked, sizeof(asked));
    esp_ping_get_profile(session, ESP_PING_PROF_REPLY, &answered, sizeof(answered));
    ESP_LOGW(TAG, "Der Router beantwortet %lu von %lu Anfragen, Empfang %d dBm", static_cast<unsigned long>(answered),
             static_cast<unsigned long>(asked), wifiRssi());
    esp_ping_delete_session(session);
}

void wifiProbe()
{
    esp_netif_ip_info_t info = {};
    esp_netif_t* netif       = esp_netif_get_default_netif();
    if (!netif || esp_netif_get_ip_info(netif, &info) != ESP_OK || info.gw.addr == 0) return;
    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    ip_addr_set_ip4_u32(&config.target_addr, info.gw.addr);
    config.interval_ms          = 300;
    esp_ping_callbacks_t events = {};
    events.on_ping_end          = onProbed;
    esp_ping_handle_t session   = nullptr;
    if (esp_ping_new_session(&config, &events, &session) == ESP_OK) esp_ping_start(session);
}

WifiState wifiState()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state;
}

std::string wifiSsid()
{
    std::lock_guard<std::mutex> lock(mutex);
    return ssid;
}

std::string wifiIp()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state == WifiState::Connected ? ip : "";
}

std::string wifiError()
{
    std::lock_guard<std::mutex> lock(mutex);
    return error;
}

void wifiScan()
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (scanning) return;
        scanning = true;  // visible immediately, even if the task is still busy
    }
    xEventGroupSetBits(events, SCAN);
}

bool wifiScanning()
{
    std::lock_guard<std::mutex> lock(mutex);
    return scanning;
}

std::vector<WifiNet> wifiNetworks(unsigned& generation)
{
    std::lock_guard<std::mutex> lock(mutex);
    generation = networksGeneration;
    return networks;
}

bool wifiKnown(const std::string& name)
{
    const auto saved = wlanSaved();
    return std::any_of(saved.begin(), saved.end(), [&](const auto& n) { return n.ssid == name; });
}

static void request(const std::string& name, const std::string& password, bool save)
{
    std::lock_guard<std::mutex> lock(mutex);
    wantedSsid     = name;
    wantedPassword = password;
    wantedSave     = save;
    state          = WifiState::Connecting;
    ssid           = name;
    error.clear();
    xEventGroupSetBits(events, REQUEST);
}

void wifiConnect(const std::string& name, const std::string& password)
{
    request(name, password, true);
}

void wifiConnectKnown(const std::string& name)
{
    request(name, "", false);
}

}  // namespace sys
