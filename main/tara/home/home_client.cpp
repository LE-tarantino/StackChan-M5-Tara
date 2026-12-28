// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "home_client.h"
#include "core/big_json.h"
#include "core/config.h"
#include "core/sys.h"
#include "device/leds.h"
#include "net/web_socket.h"
#include <ArduinoJson.h>
#include <atomic>
#include <cmath>
#include <deque>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <mutex>

static const char* TAG = "tara-home";

static std::mutex mutex;
static std::vector<HomeEntity> entities;  // protected by mutex
static HomeLink linkState = HomeLink::NotConfigured;
static unsigned generation = 1;
static std::deque<std::string> inbox;       // received messages
static std::deque<std::string> outbox;      // commands
static std::atomic<bool> lost{false};
static std::atomic<uint32_t> wanted{1};
static TaskHandle_t task;

static uint32_t now()
{
    return esp_timer_get_time() / 1000;
}

static void setLink(HomeLink link, bool alarm = true)
{
    static bool reported = false;  // only in the task
    const bool bad       = link == HomeLink::Offline || link == HomeLink::AuthFailed;
    if (!bad) reported = false;
    if (bad && alarm && !reported) {
        reported = true;
        leds::error();
    }
    std::lock_guard<std::mutex> lock(mutex);
    linkState = link;
}

static std::string socketUrl(std::string url)
{
    while (!url.empty() && url.back() == '/') url.pop_back();
    if (url.rfind("https://", 0) == 0) return "wss://" + url.substr(8) + "/api/websocket";
    if (url.rfind("http://", 0) == 0) return "ws://" + url.substr(7) + "/api/websocket";
    return "ws://" + url + "/api/websocket";
}

static void applyState(HomeEntity& e, JsonObjectConst s)
{
    if (s["s"].is<const char*>()) e.state = s["s"].as<const char*>();
    JsonObjectConst a = s["a"];
    if (a["unit_of_measurement"].is<const char*>()) e.unit = a["unit_of_measurement"].as<const char*>();
    if (a["device_class"].is<const char*>()) e.deviceClass = a["device_class"].as<const char*>();
    if (a["friendly_name"].is<const char*>()) e.name = a["friendly_name"].as<const char*>();
    if (a["supported_color_modes"].is<JsonArrayConst>()) {
        e.dimmable = false;
        for (JsonVariantConst mode : a["supported_color_modes"].as<JsonArrayConst>()) {
            if (mode != "onoff" && mode != "unknown") e.dimmable = true;
        }
    }
    if (!a["brightness"].isUnbound()) {
        const int raw = a["brightness"] | -1;
        e.brightness  = raw < 0 ? -1 : std::max(1, static_cast<int>(lroundf(raw * 100 / 255.0f)));
    }
    if (e.state == "off") e.brightness = -1;
}

static std::string authMessage(const std::string& token)
{
    JsonDocument auth;
    auth["type"]         = "auth";
    auth["access_token"] = token;
    std::string text;
    serializeJson(auth, text);
    return text;
}

static HomeEntity* find(const char* id)
{
    for (auto& e : entities) {
        if (e.entity == id) return &e;
    }
    return nullptr;
}

// Answer to subscribe_entities: "a" = complete states, "c" = changes, "r" = removed
static void handleEvent(JsonObjectConst event)
{
    std::lock_guard<std::mutex> lock(mutex);
    for (JsonPairConst p : event["a"].as<JsonObjectConst>()) {
        if (HomeEntity* e = find(p.key().c_str())) applyState(*e, p.value());
    }
    for (JsonPairConst p : event["c"].as<JsonObjectConst>()) {
        HomeEntity* e = find(p.key().c_str());
        if (!e) continue;
        applyState(*e, p.value()["+"]);
        for (JsonVariantConst gone : p.value()["-"]["a"].as<JsonArrayConst>()) {
            if (gone == "brightness") e->brightness = -1;
        }
    }
    for (JsonVariantConst id : event["r"].as<JsonArrayConst>()) {
        if (HomeEntity* e = find(id | "")) e->state = "unavailable";
    }
    generation++;
}

static void homeTask(void*)
{
    std::unique_ptr<WebSocket> socket;
    uint32_t seen = 0, lastSeen = 0, nextTry = 0, waitMs = 3000;
    int id = 1;
    bool subscribed = false;
    int areasId     = 0;  // request for the rooms while it is open
    uint32_t areasSince = 0;
    Config c;

    while (true) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
        if (seen != wanted) {
            seen = wanted;
            c    = configGet();
            socket.reset();
            subscribed = false;
            nextTry    = 0;
            waitMs     = 3000;
            std::lock_guard<std::mutex> lock(mutex);
            entities.clear();
            for (const auto& id : c.haDevices) entities.push_back({.entity = id, .number = static_cast<int>(entities.size()) + 1});
            generation++;
            linkState = c.haUrl.empty() || c.haToken.empty() ? HomeLink::NotConfigured
                        : c.haDevices.empty()                ? HomeLink::NoDevices
                                                             : HomeLink::Connecting;
        }
        if (c.haUrl.empty() || c.haToken.empty() || c.haDevices.empty()) continue;
        if (sys::wifiRssi() == 0) {
            socket.reset();
            subscribed = false;
            nextTry    = 0;
            setLink(HomeLink::Offline, false);  // Wi-Fi reports back on its own
            continue;
        }

        if (!socket) {
            if (nextTry && static_cast<int32_t>(now() - nextTry) < 0) continue;
            {
                std::lock_guard<std::mutex> lock(mutex);
                inbox.clear();
                outbox.clear();
            }
            lost       = false;
            subscribed = false;
            id         = 1;
            areasId    = 0;
            socket     = std::make_unique<WebSocket>(2);
            socket->onText = [](std::string_view text) {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    if (inbox.size() < 64) inbox.emplace_back(text);
                }
                xTaskNotifyGive(task);
            };
            socket->onClosed = []() {
                lost = true;
                xTaskNotifyGive(task);
            };
            if (!socket->connect(socketUrl(c.haUrl))) {
                ESP_LOGW(TAG, "keine Verbindung");
                socket.reset();
                setLink(HomeLink::Offline);
                nextTry = (now() + waitMs) | 1;
                waitMs  = std::min<uint32_t>(waitMs * 2, 60000);
                continue;
            }
            lastSeen = now();
        }

        // Process messages
        while (socket) {
            std::string text;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (inbox.empty()) break;
                text = std::move(inbox.front());
                inbox.pop_front();
            }
            lastSeen = now();
            JsonDocument doc;
            if (deserializeJson(doc, text)) continue;
            const std::string type = doc["type"] | "";
            if (type == "auth_required") {
                socket->send(authMessage(c.haToken));
            } else if (type == "auth_invalid") {
                // Do not go on trying: Home Assistant would block the address
                socket.reset();
                setLink(HomeLink::AuthFailed);
                nextTry = (now() + 10 * 60 * 1000) | 1;
            } else if (type == "auth_ok") {
                JsonDocument sub;
                sub["id"]   = id++;
                sub["type"] = "subscribe_entities";
                for (const auto& id : c.haDevices) sub["entity_ids"].add(id);
                std::string out;
                serializeJson(sub, out);
                socket->send(out);
                subscribed = true;
                waitMs     = 3000;
                // The connection is only complete with the rooms, otherwise the tiles jump around
                areasId    = id++;
                areasSince = now();
                socket->send(areasRequest(areasId, &c.haDevices.list()));
            } else if (type == "event" && areasId && doc["id"] == areasId) {
                std::vector<HomeArea> areas;
                if (parseAreas(doc["event"]["result"], areas)) {
                    std::lock_guard<std::mutex> lock(mutex);
                    applyAreas(areas, entities);
                    generation++;
                } else {
                    ESP_LOGW(TAG, "Räume unlesbar");
                }
                // Otherwise Home Assistant keeps the template up to date
                socket->send("{\"id\":" + std::to_string(id++) + ",\"type\":\"unsubscribe_events\",\"subscription\":" +
                             std::to_string(areasId) + "}");
                areasId = 0;
                setLink(HomeLink::Online);
            } else if (type == "result" && areasId && doc["id"] == areasId) {
                if (!(doc["success"] | true)) {
                    ESP_LOGW(TAG, "keine Räume: %s", doc["error"]["message"] | "?");
                    areasId = 0;
                    setLink(HomeLink::Online);
                }
            } else if (type == "event" && doc["event"]["result"].isUnbound()) {
                handleEvent(doc["event"]);
            } else if (type == "result" && !(doc["success"] | true)) {
                leds::error();
                ESP_LOGW(TAG, "abgelehnt: %s", doc["error"]["message"] | "?");
            }
        }

        if (socket && areasId && now() - areasSince > 5000) {
            ESP_LOGW(TAG, "keine Antwort zu den Räumen");
            areasId = 0;
            setLink(HomeLink::Online);
        }

        // Send commands
        while (socket && subscribed) {
            std::string text;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (outbox.empty()) break;
                text = std::move(outbox.front());
                outbox.pop_front();
            }
            JsonDocument doc;
            deserializeJson(doc, text);
            doc["id"] = id++;
            text.clear();
            serializeJson(doc, text);
            socket->send(text);
        }

        // Sign of life: Home Assistant answers ping with pong
        static uint32_t lastPing = 0;
        if (socket && subscribed && now() - lastSeen > 30000 && now() - lastPing > 10000) {
            lastPing = now();
            socket->send("{\"id\":" + std::to_string(id++) + ",\"type\":\"ping\"}");
        }
        if (socket && (lost || now() - lastSeen > 60000)) {
            socket.reset();
            subscribed = false;
            setLink(HomeLink::Offline);
            nextTry = (now() + waitMs) | 1;
            waitMs  = std::min<uint32_t>(waitMs * 2, 60000);
        }
    }
}

void homeBegin()
{
    if (task) return;
    xTaskCreatePinnedToCoreWithCaps(homeTask, "home", 10 * 1024, nullptr, 1, &task, 0, MALLOC_CAP_SPIRAM);
}

void homeReconfigure()
{
    wanted++;
    if (task) xTaskNotifyGive(task);
}

HomeLink homeGet(std::vector<HomeEntity>& out, unsigned& seen)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (seen != generation) {
        out  = entities;
        seen = generation;
    }
    return linkState;
}

static void call(const std::string& domain, const char* service, const std::string& entity, int percent = -1)
{
    JsonDocument doc;
    doc["type"]                = "call_service";
    doc["domain"]              = domain;
    doc["service"]             = service;
    doc["target"]["entity_id"] = entity;
    if (percent >= 0) doc["service_data"]["brightness_pct"] = percent;
    std::string text;
    serializeJson(doc, text);
    std::lock_guard<std::mutex> lock(mutex);
    if (linkState == HomeLink::Online && outbox.size() < 8) outbox.push_back(text);
}

void homeTap(const std::string& entity)
{
    const HomeEntity e{.entity = entity};
    const std::string d = e.domain();
    if (d == "button" || d == "input_button") {
        call(d, "press", entity);
    } else if (homeAction(e) == HomeAction::Run) {
        call(d, "turn_on", entity);
    } else if (d == "media_player") {
        call(d, "media_play_pause", entity);
    } else if (homeAction(e) == HomeAction::Toggle) {
        call(d, "toggle", entity);
    }
    if (task) xTaskNotifyGive(task);
}

void homeDim(const std::string& entity, int percent)
{
    call("light", "turn_on", entity, std::max(1, std::min(100, percent)));
    if (task) xTaskNotifyGive(task);
}

HomeReply homeRender(const Config& c, const std::string& request, JsonDocument& result, uint32_t timeoutMs)
{
    std::mutex guard;
    std::deque<std::string> received;
    const SemaphoreHandle_t signal = xSemaphoreCreateBinary();
    if (!signal) return HomeReply::Broken;
    HomeReply reply = HomeReply::NoAnswer;
    {
        // Ends before everything the callbacks use
        auto socket = std::make_unique<WebSocket>(3);
        std::atomic<bool> closed{false};
        socket->onText = [&](std::string_view text) {
            {
                std::lock_guard<std::mutex> lock(guard);
                if (received.size() < 8) received.emplace_back(text);
            }
            xSemaphoreGive(signal);
        };
        socket->onClosed = [&]() {
            closed = true;
            xSemaphoreGive(signal);
        };
        const uint32_t start = now();
        bool done            = !socket->connect(socketUrl(c.haUrl));
        while (!done) {
            const uint32_t used = now() - start;
            if (used >= timeoutMs) break;
            xSemaphoreTake(signal, pdMS_TO_TICKS(timeoutMs - used));
            while (!done) {
                std::string text;
                {
                    std::lock_guard<std::mutex> lock(guard);
                    if (received.empty()) break;
                    text = std::move(received.front());
                    received.pop_front();
                }
                JsonDocument doc(bigJson());
                if (deserializeJson(doc, text)) continue;
                const std::string type = doc["type"] | "";
                if (type == "auth_required") {
                    socket->send(authMessage(c.haToken));
                } else if (type == "auth_ok") {
                    socket->send(request);
                } else if (type == "event") {
                    reply = templateResult(doc["event"]["result"], result) ? HomeReply::Ok : HomeReply::Broken;
                    done  = true;
                } else if (type == "auth_invalid") {
                    reply = HomeReply::Rejected;
                    done  = true;
                } else if (type == "result" && !(doc["success"] | true)) {
                    ESP_LOGW(TAG, "Vorlage: %s", doc["error"]["message"] | "?");
                    reply = HomeReply::Broken;
                    done  = true;
                }
            }
            if (closed) break;
        }
        // No more callbacks before closed disappears
        socket.reset();
    }
    vSemaphoreDelete(signal);
    return reply;
}
